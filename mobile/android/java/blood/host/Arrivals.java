// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/{ShareReceiver,ForeignIntents,Notifications}.java
// (Apache-2.0, Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.content.pm.ResolveInfo;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * What an activity was started with: a link, a file to open, what another app shares, a notification that was pressed.
 * Any app can send such an intent, so none of it is to be trusted: the app gets copies of what other apps give out, and
 * never something that belongs to the app itself.
 */
final class Arrivals {
    private Arrivals() {}

    /** How much is taken from one share: how many files, and bytes in each. */
    private static final int MOST_FILES = 100;
    private static final long MOST_BYTES = 1L << 30;
    /** The longest text that is taken, in characters. */
    private static final int MOST_TEXT = 1 << 20;

    /** Tells the app of an intent. Returns whether it says anything that an app would want to know. */
    static boolean take(AppView view, Intent intent) {
        // Opened again from the list of apps, which gives the old intent once more.
        if (intent == null || (intent.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) return false;
        String action = intent.getAction() != null ? intent.getAction() : "";
        try {
            switch (action) {
                case Notices.PRESSED: return pressed(view, intent);
                case Intent.ACTION_VIEW: return viewed(view, intent);
                case Intent.ACTION_SEND: case Intent.ACTION_SEND_MULTIPLE: return shared(view, intent, action);
                default: return foreign(view, intent, action);
            }
        } catch (RuntimeException e) {
            // Something of a class that this app does not have, which another app may send on purpose.
            Log.w("blood", "an intent that is not to be read", e);
            return false;
        }
    }

    private static void tell(AppView view, Answer a) {
        view.services.tell(Services.SYSTEM, a.bytes());
    }

    private static boolean pressed(AppView view, Intent intent) {
        String id = intent.getStringExtra(Notices.ID), button = intent.getStringExtra(Notices.BUTTON);
        if (id == null) return false;
        // Android takes it away only after a press on the notification itself.
        if (button != null && !button.isEmpty()) Notices.withdraw(view.getContext(), id);
        tell(view, new Answer(Answer.NOTICE_PRESSED, id).text(button));
        return true;
    }

    private static boolean viewed(AppView view, Intent intent) {
        Uri at = intent.getData();
        if (at == null || at.getScheme() == null) return false;
        if (!at.getScheme().equalsIgnoreCase("content")) {
            // No other app can hand over a file by its path, but one may try to show the app one of its own.
            if (at.getScheme().equalsIgnoreCase("file")) return false;
            tell(view, new Answer(Answer.LINK, "").text(at.toString()));
            return true;
        }
        return files(view, new ArrayList<>(Arrays.asList(at)), null);
    }

    @SuppressWarnings("deprecation")
    private static boolean shared(AppView view, Intent intent, String action) {
        boolean any = false;
        CharSequence text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT), subject = intent.getCharSequenceExtra(Intent.EXTRA_SUBJECT);
        if (text != null && text.length() > 0 && takes(view.getContext(), action, "text/plain")) {
            tell(view, new Answer(Answer.SHARED, "").text(cut(text)).text(subject != null ? cut(subject) : ""));
            any = true;
        }
        List<Uri> all = new ArrayList<>();
        if (action.equals(Intent.ACTION_SEND)) {
            if (intent.getParcelableExtra(Intent.EXTRA_STREAM) instanceof Uri) all.add(intent.getParcelableExtra(Intent.EXTRA_STREAM));
        } else {
            List<?> several = intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
            if (several != null) for (Object one : several) if (one instanceof Uri && !all.contains(one)) all.add((Uri) one);
        }
        ClipData more = intent.getClipData();
        for (int i = 0; all.isEmpty() && more != null && i < more.getItemCount(); i++) if (more.getItemAt(i).getUri() != null) all.add(more.getItemAt(i).getUri());
        return files(view, all, action) || any;
    }

    private static String cut(CharSequence s) {
        return s.subSequence(0, Math.min(s.length(), MOST_TEXT)).toString();
    }

    /** Whether the manifest says that an activity of the app takes this. Others may send what it does not name. */
    private static boolean takes(Context context, String action, String type) {
        Intent like = new Intent(action).setType(type).setPackage(context.getPackageName()).addCategory(Intent.CATEGORY_DEFAULT);
        List<ResolveInfo> all = context.getPackageManager().queryIntentActivities(like, 0);
        return !all.isEmpty();
    }

    /** Whether another app hands this out, and not somebody who wants to read files of this one through it. */
    private static boolean isTheirs(Context context, Uri uri) {
        if (!"content".equals(uri.getScheme()) || uri.getAuthority() == null) return false;
        // Another profile of the user stands before it.
        String authority = uri.getAuthority().substring(uri.getAuthority().lastIndexOf('@') + 1);
        try {
            ProviderInfo[] own = context.getPackageManager().getPackageInfo(context.getPackageName(), PackageManager.GET_PROVIDERS).providers;
            if (own != null) for (ProviderInfo p : own) if (p.authority != null && Arrays.asList(p.authority.split(";")).contains(authority)) return false;
        } catch (PackageManager.NameNotFoundException e) {
            return false;
        }
        return !authority.equals(FilesProvider.authority(context));
    }

    /** @param action for what the manifest has to name the type of each, or null */
    private static boolean files(AppView view, List<Uri> all, String action) {
        Context context = view.getContext();
        all.removeIf(u -> !isTheirs(context, u));
        if (all.isEmpty()) return false;
        List<Uri> some = all.subList(0, Math.min(all.size(), MOST_FILES));
        Program to = view.program();
        Services.worker.execute(() -> {
            for (Uri uri : some) {
                try {
                    String type = context.getContentResolver().getType(uri);
                    if (action != null && type != null && !takes(context, action, type)) {
                        Log.w("blood", "the manifest does not say that the app takes " + type);
                        continue;
                    }
                    String path = Copies.one(context, uri, Copies.folder(context), MOST_BYTES).getPath();
                    Services.tell(to, Services.SYSTEM, new Answer(Answer.OPEN, "").text(path).bytes());
                } catch (IOException | RuntimeException e) {
                    Log.w("blood", "cannot read a file that another app gave", e);
                }
            }
        });
        return true;
    }

    /**
     * A notification that other code in the app has shown, such as the library of a service that sends them. They
     * start the app with what the server sent. Android does not say so, but an intent like that has no other meaning.
     */
    private static boolean foreign(AppView view, Intent intent, String action) {
        if (action.startsWith("android.") && !action.equals(Intent.ACTION_MAIN)) return false;
        Bundle all = intent.getExtras();
        if (all == null) return false;
        JSONObject data = new JSONObject();
        for (String key : all.keySet()) {
            // What the launcher and the system put in.
            if (key.startsWith("android.") || key.startsWith("com.android.") || key.startsWith("androidx.") || key.equals("profile")) continue;
            put(data, key, json(all.get(key)));
        }
        if (data.length() == 0) return false;
        if (intent.getDataString() != null && !data.has("link")) put(data, "link", intent.getDataString());
        tell(view, new Answer(Answer.PUSHED, "").u8(1).text("").text("").text(data.toString()));
        return true;
    }

    private static void put(JSONObject to, String key, Object value) {
        try {
            to.put(key, value);
        } catch (JSONException e) {
            // A number that JSON cannot say.
        }
    }

    private static Object json(Object value) {
        if (value instanceof Bundle) {
            JSONObject out = new JSONObject();
            for (String key : ((Bundle) value).keySet()) put(out, key, json(((Bundle) value).get(key)));
            return out;
        }
        if (value instanceof Object[]) value = Arrays.asList((Object[]) value);
        if (value instanceof List) {
            JSONArray out = new JSONArray();
            for (Object one : (List<?>) value) out.put(json(one));
            return out;
        }
        return value == null ? JSONObject.NULL : value instanceof Number || value instanceof Boolean ? value : value.toString();
    }
}
