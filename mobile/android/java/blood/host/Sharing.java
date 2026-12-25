// Ported from nsh crates/nsh-extra/src/share/android.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.PendingIntent;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** Android's sheet for sharing with other apps. */
final class Sharing {
    /** How long after the sheet Android may still say which app was chosen, in milliseconds. */
    private static final long PATIENCE = 1000;

    private final Services services;
    /** Those that wait for that. The app chosen comes from elsewhere, so all share this. */
    private static final Map<String, Sharing> waiting = new HashMap<>();

    Sharing(Services services) {
        this.services = services;
    }

    private static byte[] ended(String tag, boolean shared, String with) {
        return new Answer(Answer.SHARE_ENDED, tag).flag(shared).text(with).bytes();
    }

    byte[] share(String tag, Wire in, byte[] ask) {
        Context context = services.context();
        String title = in.str(), text = in.str(), url = in.str();
        List<String> paths = in.texts();
        ArrayList<Uri> files = new ArrayList<>();
        for (String p : paths) files.add(Services.uriOf(context, p));
        if (text.isEmpty() && url.isEmpty() && files.isEmpty()) throw new Answer.Refused(Answer.INVALID, "there is nothing to share");
        Intent send = new Intent(files.size() > 1 ? Intent.ACTION_SEND_MULTIPLE : Intent.ACTION_SEND);
        String words = text + (text.isEmpty() || url.isEmpty() ? "" : "\n") + url;
        if (!words.isEmpty()) send.putExtra(Intent.EXTRA_TEXT, words);
        if (!title.isEmpty()) send.putExtra(Intent.EXTRA_SUBJECT, title).putExtra(Intent.EXTRA_TITLE, title);
        send.setType(files.isEmpty() ? "text/plain" : typeOf(paths));
        if (!files.isEmpty()) {
            if (files.size() > 1) send.putParcelableArrayListExtra(Intent.EXTRA_STREAM, files); else send.putExtra(Intent.EXTRA_STREAM, files.get(0));
            // The app that is chosen may read what is in here.
            ClipData all = new ClipData("", new String[] {send.getType()}, new ClipData.Item(files.get(0)));
            for (Uri u : files.subList(1, files.size())) all.addItem(new ClipData.Item(u));
            send.setClipData(all);
            send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        }
        Intent told = new Intent(context, Broadcasts.class).setAction(Broadcasts.CHOSEN).putExtra(Broadcasts.TAG, tag);
        PendingIntent chosen = PendingIntent.getBroadcast(context, tag.hashCode(), told, PendingIntent.FLAG_UPDATE_CURRENT | (Newer.has(31) ? Newer.MUTABLE : 0));
        waiting.put(tag, this);
        try {
            Helper.of(services.activity()).start(services.view, Intent.createChooser(send, title.isEmpty() ? null : title, chosen.getIntentSender()), Services.SYSTEM, ask, null);
        } catch (RuntimeException e) {
            waiting.remove(tag);
            throw e;
        }
        return null;
    }

    /** One type for all files: what they have in common. */
    private static String typeOf(List<String> paths) {
        String all = null;
        for (String p : paths) {
            String type = FilesProvider.typeOf(p);
            if (all == null || all.equals(type)) all = type;
            else all = all.substring(0, all.indexOf('/')).equals(type.substring(0, type.indexOf('/'))) ? type.substring(0, type.indexOf('/')) + "/*" : "*/*";
        }
        return all;
    }

    /** The sheet is gone, and nobody says whether something was chosen. */
    void ended(String tag) {
        waiting.put(tag, this);
        AppView.main.postDelayed(() -> {
            if (waiting.remove(tag) != null) services.tell(Services.SYSTEM, ended(tag, false, ""));
        }, PATIENCE);
    }

    static void chosen(String tag, String by) {
        Sharing s = waiting.remove(tag);
        if (s != null) s.services.tell(Services.SYSTEM, ended(tag, true, by));
    }
}
