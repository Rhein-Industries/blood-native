package blood.host;

import android.content.Context;
import android.text.Layout;
import android.view.View;
import android.view.View.MeasureSpec;
import android.view.ViewGroup.LayoutParams;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.CompoundButton;
import android.widget.ProgressBar;
import android.widget.SeekBar;
import android.widget.Switch;

/** One of Android's own controls, for a control node. */
final class ControlBox {
    static final int BUTTON = 0, CHECKBOX = 1, SWITCH = 2, SLIDER = 3, PROGRESS = 4, SPINNER = 5;
    /** Sliders and progress bars count in whole steps. */
    private static final int STEPS = 10000;
    /** These have hardly any width of their own, in points. */
    private static final int LEAST_WIDTH = 120;

    final int kind;
    final View view;
    private final NodeView node;
    /** Set while the app changes the control, which must not come back as the user's doing. */
    private boolean silent;
    private double lo, hi = 1, value;

    ControlBox(int kind, NodeView node, Context context) {
        this.kind = kind;
        this.node = node;
        view = make(kind, context);
        switch (kind) {
            case BUTTON:
                view.setOnClickListener(v -> node.send(Events.PRESS, 1));
                break;
            case CHECKBOX: case SWITCH:
                ((CompoundButton) view).setOnCheckedChangeListener((v, on) -> { if (!silent) node.send(Events.TOGGLE, on ? 1 : 0); });
                break;
            case SLIDER:
                ((SeekBar) view).setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                    @Override public void onProgressChanged(SeekBar bar, int at, boolean byUser) {
                        if (byUser && !silent) node.send(Events.NUMBER, lo + (hi - lo) * at / STEPS);
                    }
                    @Override public void onStartTrackingTouch(SeekBar bar) {}
                    @Override public void onStopTrackingTouch(SeekBar bar) {}
                });
                break;
            default: break;
        }
    }

    private static View make(int kind, Context context) {
        switch (kind) {
            case CHECKBOX: return new CheckBox(context);
            case SWITCH: return new Switch(context);
            case SLIDER: {
                SeekBar bar = new SeekBar(context);
                bar.setMax(STEPS);
                bar.setKeyProgressIncrement(STEPS / 100);
                return bar;
            }
            case PROGRESS: {
                ProgressBar bar = new ProgressBar(context, null, android.R.attr.progressBarStyleHorizontal);
                bar.setMax(STEPS);
                return bar;
            }
            case SPINNER: return new ProgressBar(context, null, android.R.attr.progressBarStyleSmall);
            default: {
                Button b = new Button(context);
                // Labels stay as the app writes them.
                b.setAllCaps(false);
                return b;
            }
        }
    }

    /** Whether it answers to touch. */
    boolean live() {
        return kind != PROGRESS && kind != SPINNER;
    }

    static int kindOf(byte[] content) {
        return Math.min(new Wire(content).u8(), SPINNER);
    }

    void show(byte[] content) {
        Wire in = new Wire(content);
        in.u8();
        value = in.f64();
        lo = in.f64();
        hi = Math.max(in.f64(), lo);
        String label = in.str();
        // If the user is ahead of the app, it answers that next.
        boolean ahead = node.app.waits(kind == SLIDER ? Events.NUMBER : Events.TOGGLE, node);
        silent = true;
        try {
            switch (kind) {
                case BUTTON: label((Button) view, label); break;
                case CHECKBOX: label((CheckBox) view, label); if (!ahead) ((CheckBox) view).setChecked(value != 0); break;
                case SWITCH: if (!ahead) ((Switch) view).setChecked(value != 0); break;
                case SLIDER: {
                    if (ahead) break;
                    SeekBar bar = (SeekBar) view;
                    int at = hi > lo ? (int) Math.round(Math.min(Math.max((value - lo) / (hi - lo), 0), 1) * STEPS) : 0;
                    if (bar.getProgress() != at) bar.setProgress(at);
                    break;
                }
                case PROGRESS: {
                    ProgressBar bar = (ProgressBar) view;
                    bar.setIndeterminate(value < 0);
                    if (value >= 0) bar.setProgress((int) Math.round(Math.min(value, 1) * STEPS));
                    break;
                }
                default: break;
            }
        } finally {
            silent = false;
        }
        if (!label.isEmpty() && kind != BUTTON && kind != CHECKBOX) view.setContentDescription(label);
    }

    private static void label(android.widget.TextView v, String label) {
        if (!label.contentEquals(v.getText())) v.setText(label);
    }

    /** Presses it for a screen reader or a key. */
    boolean click() {
        return live() && view.performClick();
    }

    /** Measures with one sample of each kind. */
    static final class Gauge {
        private final Units units;
        private final View[] samples = new View[SPINNER + 1];

        Gauge(Units units) {
            this.units = units;
        }

        /** @param width the width in points if it is known, else less than zero and {@code room} is what there is */
        double[] measure(byte[] content, double width, double room) {
            Wire in = new Wire(content);
            int kind = Math.min(in.u8(), SPINNER);
            in.f64();
            in.f64();
            in.f64();
            String label = in.str();
            View v = samples[kind];
            if (v == null) {
                v = samples[kind] = make(kind, units.context);
                v.setLayoutParams(new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT));
            }
            if (kind == BUTTON || kind == CHECKBOX) label((android.widget.TextView) v, label);
            v.measure(MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED), MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED));
            double limit = (width >= 0 ? width : room) * units.density;
            if ((kind == BUTTON || kind == CHECKBOX) && limit < v.getMeasuredWidth() - 0.5) {
                // A label that is too long for one line goes on in the next.
                android.widget.TextView t = (android.widget.TextView) v;
                CharSequence shown = t.getLayout().getText();
                int own = v.getMeasuredWidth(), beside = own - (int) Math.ceil(Layout.getDesiredWidth(shown, t.getPaint()));
                int px = (int) Math.ceil(Math.max(0, limit) - 0.01);
                if (width < 0) px = Math.min(own, Math.max(px, beside + TextBlock.longest(shown, t.getPaint())));
                v.measure(MeasureSpec.makeMeasureSpec(px, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED));
            }
            double w = v.getMeasuredWidth() / units.density, h = v.getMeasuredHeight() / units.density;
            if (kind == SLIDER || kind == PROGRESS) w = Math.max(w, LEAST_WIDTH);
            // Text sits on its line only once it has been laid out.
            v.layout(0, 0, v.getMeasuredWidth(), v.getMeasuredHeight());
            int base = v.getBaseline();
            return new double[] {w, h, base >= 0 ? base / units.density : h};
        }
    }
}
