// Ported from nsh crates/nsh-platform-android/src/{activity,permissions,receiver,proxy}.rs (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.lang.ref.WeakReference;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.WeakHashMap;

/**
 * What only Android has, for the Blood package {@code android}: {@code ask.blood} there describes the same bytes.
 * Change both together.
 */
final class Phone {
    private static final int PERMISSIONS = 1, START = 2, CAN_START = 3, HEAR = 4, DEAF = 5;
    private static final int TOLD_PERMISSIONS = 3, TOLD_RETURNED = 4, TOLD_CAN_START = 5, TOLD_HEARD = 6, TOLD_CALLED = 7;
    /** Kinds of extras. */
    private static final int TEXT = 1, INT = 2, LONG = 3, REAL = 4, YES = 5, TEXTS = 6, BYTES = 7, FILE = 8;

    private final Services services;

    Phone(Services services) {
        this.services = services;
    }

    byte[] ask(int kind, String tag, Wire in) throws IOException {
        Context context = services.context();
        switch (kind) {
            case PERMISSIONS: {
                List<String> names = in.texts();
                List<String> open = new ArrayList<>();
                if (in.flag()) for (String n : names) if (Permissions.state(context, Actions.activity(context), n).equals(Permissions.DEFAULT)) open.add(n);
                byte[] ask = new Answer(kind, tag).texts(names).bytes();
                if (open.isEmpty()) return states(tag, after(ask));
                Helper.of(services.activity()).allow(services.view, open.toArray(new String[0]), Services.ANDROID, ask);
                return null;
            }
            case START: {
                Intent intent = intent(in);
                String writes = in.maybe();
                boolean reads = in.flag();
                String path = null;
                if (writes != null) {
                    File file = new File(Copies.folder(FilesProvider.outputs(context)), writes.replaceAll("[/\\\\]", "_"));
                    if (!file.createNewFile()) throw new IOException("cannot make " + file);
                    path = file.getPath();
                    grant(intent, Services.uriOf(context, path), Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    intent.putExtra(android.provider.MediaStore.EXTRA_OUTPUT, Services.uriOf(context, path));
                }
                Helper.of(services.activity()).start(services.view, intent, Services.ANDROID, new Answer(kind, tag).flag(reads).bytes(), path);
                return null;
            }
            case CAN_START: return new Answer(TOLD_CAN_START, tag).flag(intent(in).resolveActivity(context.getPackageManager()) != null).bytes();
            case HEAR: return hear(tag, in.texts());
            case DEAF: deaf(tag); return Answer.done(tag);
            default: throw Services.none("this host does not know the request");
        }
    }

    private static Wire after(byte[] ask) {
        Wire in = new Wire(ask);
        in.u8();
        in.str();
        return in;
    }

    /** What the user allows now of what was asked for. */
    byte[] states(String tag, Wire in) {
        Context context = services.context();
        List<String> all = new ArrayList<>();
        for (String name : in.texts()) all.add(Permissions.state(context, Actions.activity(context), name));
        return new Answer(TOLD_PERMISSIONS, tag).texts(all).bytes();
    }

    /** What an activity has answered: its number, the files that it wrote or that its answer points at, and the answer. */
    byte[] came(String tag, Wire in, String file, int result, Intent data) throws IOException {
        Context context = services.context();
        List<String> files = new ArrayList<>();
        if (file != null) {
            // It may have made none, whatever it says.
            if (result == Activity.RESULT_OK && new File(file).length() > 0) files.add(file); else Copies.delete(new File(file).getParentFile());
        }
        if (in.flag() && result == Activity.RESULT_OK && data != null) {
            List<Uri> uris = new ArrayList<>();
            if (data.getData() != null) uris.add(data.getData());
            ClipData more = data.getClipData();
            for (int i = 0; more != null && i < more.getItemCount(); i++) if (more.getItemAt(i).getUri() != null && !uris.contains(more.getItemAt(i).getUri())) uris.add(more.getItemAt(i).getUri());
            uris.removeIf(u -> !"content".equals(u.getScheme()));
            if (!uris.isEmpty()) files.addAll(Copies.of(context, uris, Long.MAX_VALUE));
        }
        Answer out = new Answer(TOLD_RETURNED, tag).u32(result).texts(files).flag(data != null);
        if (data != null) write(out, data);
        return out.bytes();
    }

    // ---- broadcasts ----

    private static final class Ear extends BroadcastReceiver {
        /** Not to keep an app that is over. */
        private final WeakReference<Program> to;
        private final String tag;

        Ear(Program to, String tag) {
            this.to = new WeakReference<>(to);
            this.tag = tag;
        }

        @Override public void onReceive(Context context, Intent intent) {
            Program p = to.get();
            if (p != null) Services.tell(p, Services.ANDROID, write(new Answer(TOLD_HEARD, tag), intent).bytes());
        }
    }

    /** Who listens for which app, whatever view shows it. */
    private static final Map<Program, Map<String, Ear>> ears = new WeakHashMap<>();

    private Map<String, Ear> ears() {
        return ears.computeIfAbsent(services.view.program(), p -> new HashMap<>());
    }

    private byte[] hear(String tag, List<String> actions) {
        if (actions.isEmpty()) throw new Answer.Refused(Answer.INVALID, "there is nothing to listen to");
        deaf(tag);
        Ear e = new Ear(services.view.program(), tag);
        IntentFilter f = new IntentFilter();
        for (String a : actions) f.addAction(a);
        Context app = services.context().getApplicationContext();
        // Only the system and the app itself are heard. Before Android 13 a permission that nobody else has sees to that.
        if (Newer.has(33)) Newer.hear(app, e, f); else app.registerReceiver(e, f, app.getPackageName() + ".blood.BROADCAST", null);
        ears().put(tag, e);
        return Answer.done(tag);
    }

    private void deaf(String tag) {
        Ear e = ears().remove(tag);
        if (e != null) services.context().getApplicationContext().unregisterReceiver(e);
    }

    /** The app is over. */
    static void forget(Context context, Program program) {
        Map<String, Ear> all = ears.remove(program);
        if (all != null) for (Ear e : all.values()) context.getApplicationContext().unregisterReceiver(e);
    }

    // ---- listeners ----

    /** An object that has these interfaces. Whatever is called on it the app hears of, by {@code tag}. */
    static Object listener(Program to, String tag, Class<?>... interfaces) {
        InvocationHandler all = (self, method, args) -> {
            if (method.getDeclaringClass() == Object.class) {
                switch (method.getName()) {
                    case "equals": return self == args[0];
                    case "hashCode": return System.identityHashCode(self);
                    default: return "listener " + tag;
                }
            }
            Answer out = new Answer(TOLD_CALLED, tag).text(method.getName());
            int n = args != null ? args.length : 0;
            out.u32(n);
            for (int i = 0; i < n; i++) value(out, args[i]);
            Services.tell(to, Services.ANDROID, out.bytes());
            return nothing(method);
        };
        ClassLoader loader = interfaces.length > 0 && interfaces[0].getClassLoader() != null ? interfaces[0].getClassLoader() : Phone.class.getClassLoader();
        return Proxy.newProxyInstance(loader, interfaces, all);
    }

    /** What a method gives back when nobody says: nothing, 0 or false. */
    private static Object nothing(Method m) {
        Class<?> r = m.getReturnType();
        if (r == boolean.class) return false;
        if (r == int.class) return 0;
        if (r == long.class) return 0L;
        if (r == float.class) return 0f;
        if (r == double.class) return 0d;
        if (r == short.class) return (short) 0;
        if (r == byte.class) return (byte) 0;
        if (r == char.class) return (char) 0;
        return null;
    }

    // ---- intents ----

    private void grant(Intent to, Uri uri, int flags) {
        to.addFlags(flags);
        ClipData all = to.getClipData();
        // Extras alone give no right to read what they name.
        if (all == null) to.setClipData(ClipData.newRawUri("", uri)); else all.addItem(new ClipData.Item(uri));
    }

    private Intent intent(Wire in) {
        Context context = services.context();
        String action = in.str(), data = in.str(), type = in.str(), app = in.str(), activity = in.str();
        List<String> categories = in.texts();
        Intent out = new Intent();
        if (!action.isEmpty()) out.setAction(action);
        Uri uri = null;
        if (data.startsWith("/")) {
            uri = Services.uriOf(context, data);
            if (type.isEmpty()) type = FilesProvider.typeOf(data);
            grant(out, uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } else if (!data.isEmpty()) {
            uri = Uri.parse(data);
        }
        if (uri != null || !type.isEmpty()) out.setDataAndType(uri, type.isEmpty() ? null : type);
        if (!activity.isEmpty()) out.setClassName(app.isEmpty() ? context.getPackageName() : app, activity); else if (!app.isEmpty()) out.setPackage(app);
        for (String c : categories) out.addCategory(c);
        out.addFlags(in.u32());
        for (int n = in.u32(); n > 0; n--) {
            String name = in.str();
            switch (in.u8()) {
                case TEXT: out.putExtra(name, in.str()); break;
                case INT: out.putExtra(name, in.u32()); break;
                case LONG: out.putExtra(name, in.u64()); break;
                case REAL: out.putExtra(name, in.any()); break;
                case YES: out.putExtra(name, in.flag()); break;
                case TEXTS: out.putExtra(name, in.texts().toArray(new String[0])); break;
                case BYTES: out.putExtra(name, in.bytes()); break;
                case FILE: {
                    Uri file = Services.uriOf(context, in.str());
                    out.putExtra(name, file);
                    grant(out, file, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    break;
                }
                default: throw new Answer.Refused(Answer.INVALID, "`" + name + "` is of a kind that this host does not know");
            }
        }
        return out;
    }

    private static Answer write(Answer out, Intent i) {
        out.text(i.getAction()).text(i.getDataString()).text(i.getType()).text(i.getPackage()).text(i.getComponent() != null ? i.getComponent().getClassName() : "");
        out.texts(i.getCategories() != null ? new ArrayList<>(i.getCategories()) : new ArrayList<>()).u32(i.getFlags());
        Bundle all;
        try {
            all = i.getExtras();
            if (all != null) all.size();
        } catch (RuntimeException e) {
            Log.w("blood", "extras that are not to be read", e);
            all = null;
        }
        List<String> names = new ArrayList<>();
        if (all != null) for (String key : all.keySet()) if (key != null) names.add(key);
        out.u32(names.size());
        for (String name : names) value(out.text(name), get(all, name));
        return out;
    }

    @SuppressWarnings("deprecation")
    private static Object get(Bundle all, String name) {
        try {
            return all.get(name);
        } catch (RuntimeException e) {
            return null;
        }
    }

    /** What has no kind of its own goes as a text that says what it is. */
    private static void value(Answer out, Object x) {
        if (x instanceof Integer || x instanceof Short || x instanceof Byte) out.u8(INT).u32(((Number) x).intValue());
        else if (x instanceof Long) out.u8(LONG).u64((Long) x);
        else if (x instanceof Number) out.u8(REAL).f64(((Number) x).doubleValue());
        else if (x instanceof Boolean) out.u8(YES).flag((Boolean) x);
        else if (x instanceof byte[]) out.u8(BYTES).bytes((byte[]) x);
        else if (x instanceof CharSequence[]) out.u8(TEXTS).texts(Arrays.asList((CharSequence[]) x));
        else if (x instanceof List && isTexts((List<?>) x)) out.u8(TEXTS).texts(texts((List<?>) x));
        else out.u8(TEXT).text(x != null ? x.toString() : "");
    }

    private static boolean isTexts(List<?> all) {
        for (Object one : all) if (!(one instanceof CharSequence)) return false;
        return true;
    }

    private static List<String> texts(List<?> all) {
        List<String> out = new ArrayList<>();
        for (Object one : all) out.add(one.toString());
        return out;
    }
}
