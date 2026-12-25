// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/SystemUi.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.List;

/** Message boxes and lists of actions over the app, in the look of the device. */
final class Dialogs {
    private final Services services;
    private final List<AlertDialog> open = new ArrayList<>();

    Dialogs(Services services) {
        this.services = services;
    }

    private static byte[] chosen(String tag, int button, CharSequence text) {
        return new Answer(Answer.CHOSEN, tag).u32(button).text(text).bytes();
    }

    /** Android has room for three buttons beside each other. More of them, and lists of actions, stand below each other. */
    byte[] alert(String tag, Wire in) {
        String title = in.str(), text = in.str();
        List<String> buttons = in.texts();
        int cancel = in.u32(), preferred = in.u32();
        boolean asks = in.flag();
        String content = asks ? in.str() : "", hint = asks ? in.str() : "";
        boolean secret = asks && in.flag(), needed = asks && in.flag();
        int loses = in.u32();
        boolean sheet = in.flag();
        if (sheet && asks) throw new Answer.Refused(Answer.INVALID, "a list of actions has no field");

        AppView view = services.view;
        services.activity();
        Context context = view.units.context;
        AlertDialog.Builder b = new AlertDialog.Builder(context);
        if (!title.isEmpty()) b.setTitle(title);
        int n = buttons.size();
        boolean list = sheet || n > 3;
        AlertDialog[] self = new AlertDialog[1];
        EditText field = asks ? new EditText(context) : null;
        boolean[] answered = {false};
        java.util.function.IntConsumer answer = button -> {
            if (answered[0]) return;
            answered[0] = true;
            services.tell(Services.SYSTEM, chosen(tag, button, field != null ? field.getText() : ""));
        };
        int red = view.isNight() ? 0xfff2b8b5 : 0xffb3261e;
        if (list) {
            LinearLayout all = column(context, view);
            if (!text.isEmpty()) all.addView(words(context, view, text));
            for (int i = 0; i < n; i++) {
                if (i == cancel) continue;
                int own = i;
                Button one = new Button(context, null, android.R.attr.borderlessButtonStyle);
                one.setAllCaps(false);
                one.setText(buttons.get(i));
                one.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
                if (i == loses) one.setTextColor(red);
                one.setOnClickListener(v -> {
                    answer.accept(own);
                    self[0].dismiss();
                });
                all.addView(one, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
            }
            ScrollView page = new ScrollView(context);
            page.addView(all);
            b.setView(page);
            if (cancel >= 0 && cancel < n) b.setNegativeButton(buttons.get(cancel), (d, w) -> answer.accept(cancel));
        } else {
            if (!text.isEmpty()) b.setMessage(text);
            if (field != null) {
                LinearLayout all = column(context, view);
                field.setText(content);
                field.setSelection(content.length());
                field.setHint(hint);
                field.setSingleLine();
                field.setInputType(InputType.TYPE_CLASS_TEXT | (secret ? InputType.TYPE_TEXT_VARIATION_PASSWORD : InputType.TYPE_TEXT_FLAG_CAP_SENTENCES));
                all.addView(field, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
                b.setView(all);
            }
            if (n == 0) b.setPositiveButton(android.R.string.ok, (d, w) -> answer.accept(Answer.NO_BUTTON));
            for (int i = 0; i < n; i++) {
                int own = i;
                DialogInterface.OnClickListener press = (d, w) -> answer.accept(own);
                // From left to right as the app has them.
                if (i == n - 1) b.setPositiveButton(buttons.get(i), press);
                else if (i == n - 2) b.setNegativeButton(buttons.get(i), press);
                else b.setNeutralButton(buttons.get(i), press);
            }
        }
        AlertDialog d = b.create();
        self[0] = d;
        // A press beside it and the button to go back.
        d.setOnCancelListener(x -> answer.accept(cancel >= 0 && cancel < n ? cancel : Answer.NO_BUTTON));
        d.setOnDismissListener(x -> {
            open.remove(d);
            answer.accept(Answer.NO_BUTTON);
        });
        open.add(d);
        if (field != null) d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE);
        d.show();
        if (list) return null;
        for (int i = 0; i < n; i++) {
            Button one = d.getButton(which(i, n));
            if (i == loses) one.setTextColor(red);
            if (i == preferred) one.setTypeface(null, android.graphics.Typeface.BOLD);
        }
        if (field == null) return null;
        field.requestFocus();
        // Enter does what the preferred button does, or the last one.
        Button enter = n == 0 ? null : d.getButton(which(preferred >= 0 && preferred < n ? preferred : n - 1, n));
        field.setOnEditorActionListener((v, action, key) -> enter != null && enter.isEnabled() && enter.performClick());
        if (!needed) return null;
        Runnable check = () -> {
            for (int i = 0; i < n; i++) if (i != cancel) d.getButton(which(i, n)).setEnabled(field.length() > 0);
        };
        check.run();
        field.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) { check.run(); }
        });
        return null;
    }

    /** Which of Android's buttons stands for number {@code i} of {@code n}. */
    private static int which(int i, int n) {
        return i == n - 1 ? DialogInterface.BUTTON_POSITIVE : i == n - 2 ? DialogInterface.BUTTON_NEGATIVE : DialogInterface.BUTTON_NEUTRAL;
    }

    private static LinearLayout column(Context context, AppView view) {
        LinearLayout all = new LinearLayout(context);
        all.setOrientation(LinearLayout.VERTICAL);
        all.setPadding(Math.round(view.units.px(16)), Math.round(view.units.px(8)), Math.round(view.units.px(16)), 0);
        return all;
    }

    private static TextView words(Context context, AppView view, String text) {
        TextView words = new TextView(context);
        words.setText(text);
        words.setTextSize(16);
        int side = Math.round(view.units.px(8));
        words.setPadding(side, 0, side, side);
        return words;
    }

    /** Whoever still waits hears that nothing was chosen. */
    void close() {
        for (AlertDialog d : new ArrayList<>(open)) d.dismiss();
    }

    /** The one on top, for tests, or null. */
    AlertDialog top() {
        return open.isEmpty() ? null : open.get(open.size() - 1);
    }
}
