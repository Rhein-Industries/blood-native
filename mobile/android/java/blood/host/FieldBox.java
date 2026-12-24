// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/InputBox.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.content.Context;
import android.graphics.Rect;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.SpanWatcher;
import android.text.Spannable;
import android.text.Spanned;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;

/** Android's own text editing, without a frame, for an input node. */
final class FieldBox extends EditText {
    private static final int TEXT = 0, PASSWORD = 1, EMAIL = 2, NUMBER = 3, PHONE = 4, URL = 5, SEARCH = 6;

    private final NodeView node;
    /** Set while the app changes the field, which must not come back as an edit. */
    private boolean silent;
    /** The text that the app knows of. */
    private String told = "";
    private int purpose = -1;
    private boolean multiline, readOnly;
    private int maxLen;
    /** The app's text while an input method is at work, which a new text would end. */
    private String held;
    /** The user's text is changing, and the app has not heard of it. */
    private boolean changing;
    /** Hears of the end of a word that an input method was writing. */
    private final SpanWatcher composed = new SpanWatcher() {
        @Override public void onSpanAdded(Spannable text, Object what, int start, int end) {}
        @Override public void onSpanChanged(Spannable text, Object what, int start, int end, int newStart, int newEnd) {}
        @Override public void onSpanRemoved(Spannable text, Object what, int start, int end) {
            // The input method may still have a text to hand over.
            if (held != null) post(FieldBox.this::putHeld);
        }
    };

    FieldBox(NodeView node, Context context) {
        super(context);
        this.node = node;
        setBackground(null);
        setPadding(0, 0, 0, 0);
        setIncludeFontPadding(false);
        setMinimumHeight(0);
        setMinHeight(0);
        setMinimumWidth(0);
        setBreakStrategy(android.text.Layout.BREAK_STRATEGY_SIMPLE);
        setHyphenationFrequency(android.text.Layout.HYPHENATION_FREQUENCY_NONE);
        setFilters(new InputFilter[] {this::filter});
        addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {
                changing = true;
            }
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) {
                changing = false;
                String now = s.toString();
                // Also said of an edit that was turned down.
                if (now.equals(told)) return;
                told = now;
                if (silent) return;
                // What the app wanted before it heard of this is out of date.
                held = null;
                node.send(Events.TEXT, 0, 0, 0, 0, 0, now);
                tellSelection();
            }
        });
        setOnEditorActionListener((v, action, key) -> {
            if (multiline) return false;
            // A hardware key comes once down and once up.
            if (key == null || (key.getAction() == KeyEvent.ACTION_DOWN && key.getRepeatCount() == 0)) node.send(Events.SUBMIT);
            return true;
        });
    }

    /**
     * Lets the user neither change a field that is only for reading nor go past its length. In a
     * field of one line, line breaks in what is pasted become spaces.
     */
    private CharSequence filter(CharSequence source, int start, int end, Spanned dest, int from, int to) {
        if (silent) return null;
        if (readOnly) return dest.subSequence(from, to);
        CharSequence in = multiline ? null : line(source, start, end);
        if (in != null) {
            source = in;
            start = 0;
            end = in.length();
        }
        if (maxLen <= 0) return in;
        int room = maxLen - (Character.codePointCount(dest, 0, dest.length()) - Character.codePointCount(dest, from, to));
        if (room <= 0) return "";
        if (Character.codePointCount(source, start, end) <= room) return in;
        return source.subSequence(start, Character.offsetByCodePoints(source, start, room));
    }

    /** The text without line breaks, with none at the end, or null if it has none. */
    private static CharSequence line(CharSequence s, int start, int end) {
        boolean any = false;
        for (int i = start; i < end; i++) any |= s.charAt(i) == '\n' || s.charAt(i) == '\r';
        if (!any) return null;
        return s.subSequence(start, end).toString().replace("\r\n", "\n").replace('\r', '\n').replaceAll("\n+$", "").replace('\n', ' ');
    }

    void show(byte[] content, Units units) {
        Wire in = new Wire(content);
        int purpose = in.u8(), align = in.u8();
        boolean multiline = in.flag();
        readOnly = in.flag();
        maxLen = in.u32();
        int hintColor = in.color();
        TextStyle style = TextStyle.read(in);
        String hint = in.str(), text = in.str();

        silent = true;
        try {
            if (purpose != this.purpose || multiline != this.multiline) {
                this.purpose = purpose;
                this.multiline = multiline;
                setKind();
            }
            setShowSoftInputOnFocus(!readOnly);
            // Android makes it as bold as the user wants.
            setTypeface(Fonts.find(units.context, style.family, style.weight, style.italic));
            setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, units.px(style.size));
            setLetterSpacing(style.spacing / style.size);
            setTextColor(style.color >>> 24 != 0 ? style.color : units.ink);
            if (hintColor >>> 24 != 0) setHintTextColor(hintColor);
            getPaint().setUnderlineText(style.underline);
            getPaint().setStrikeThruText(style.strike);
            float line = style.linePx(units);
            if (line > 0) setLineHeight(Math.max(1, Math.round(line))); else setLineSpacing(0, 1);
            setHint(hint);
            int across = align == 1 ? Gravity.CENTER_HORIZONTAL : align == 2 ? Gravity.END : Gravity.START;
            setGravity(across | (multiline ? Gravity.TOP : Gravity.CENTER_VERTICAL));
            // In a window from right to left, text of either script starts at the right.
            if (node.app.rtl && align != 1) setTextAlignment(align == 2 ? TEXT_ALIGNMENT_VIEW_END : TEXT_ALIGNMENT_VIEW_START);
            if (getText().getSpanStart(composed) < 0) getText().setSpan(composed, 0, length(), Spanned.SPAN_INCLUSIVE_INCLUSIVE);
            put(text);
        } finally {
            silent = false;
        }
    }

    private void setKind() {
        int type = InputType.TYPE_CLASS_TEXT;
        int action = EditorInfo.IME_ACTION_DONE;
        String fill = null;
        switch (purpose) {
            case PASSWORD: type |= InputType.TYPE_TEXT_VARIATION_PASSWORD; fill = AUTOFILL_HINT_PASSWORD; break;
            case EMAIL: type |= InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS; fill = AUTOFILL_HINT_EMAIL_ADDRESS; break;
            case NUMBER: type = InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL | InputType.TYPE_NUMBER_FLAG_SIGNED; break;
            case PHONE: type = InputType.TYPE_CLASS_PHONE; fill = AUTOFILL_HINT_PHONE; break;
            case URL: type |= InputType.TYPE_TEXT_VARIATION_URI; action = EditorInfo.IME_ACTION_GO; break;
            case SEARCH: action = EditorInfo.IME_ACTION_SEARCH; break;
            default: break;
        }
        if (multiline && purpose != PASSWORD) {
            if (purpose == TEXT || purpose == SEARCH) type |= InputType.TYPE_TEXT_FLAG_MULTI_LINE;
            action = EditorInfo.IME_ACTION_NONE;
        }
        setSingleLine(!multiline);
        // Which keyboard to show. The keys themselves are not restricted, as the app decides.
        setInputType(type);
        if (purpose == NUMBER || purpose == PHONE) {
            setKeyListener(android.text.method.TextKeyListener.getInstance());
            setRawInputType(type);
        }
        // Setting the type may leave a single line.
        if (multiline) setSingleLine(false);
        if (purpose == PASSWORD) setTransformationMethod(android.text.method.PasswordTransformationMethod.getInstance());
        setImeOptions(action | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        if (fill != null) setAutofillHints(fill); else setAutofillHints((String[]) null);
    }

    /** The app's text, unless the user is ahead of it: then the app answers that next. */
    private void put(String text) {
        if (node.app.waits(Events.TEXT, node)) return;
        held = null;
        if (BaseInputConnection.getComposingSpanStart(getText()) >= 0) held = text; else write(text);
    }

    private void putHeld() {
        String text = held;
        if (text == null || node.dead || BaseInputConnection.getComposingSpanStart(getText()) >= 0) return;
        silent = true;
        try {
            put(text);
        } finally {
            silent = false;
        }
    }

    /** Puts the text in, touching only the part that differs and leaving the cursor between the same letters. */
    private void write(String text) {
        Editable now = getText();
        int old = now.length(), len = text.length();
        if (old == len && text.contentEquals(now)) return;
        int head = 0, tail = 0, most = Math.min(old, len);
        while (head < most && now.charAt(head) == text.charAt(head)) head++;
        while (tail < most - head && now.charAt(old - 1 - tail) == text.charAt(len - 1 - tail)) tail++;
        int from = moved(getSelectionStart(), head, old - tail, len - old), to = moved(getSelectionEnd(), head, old - tail, len - old);
        now.replace(head, old - tail, text, head, len - tail);
        setSelection(from, to);
        // The keyboard may hold a word that is no longer there.
        InputMethodManager keyboard = getContext().getSystemService(InputMethodManager.class);
        if (isFocused() && keyboard != null) keyboard.restartInput(this);
    }

    /** Where a place in the text goes when the part from {@code head} to {@code tail} becomes longer by {@code more}. */
    private static int moved(int at, int head, int tail, int more) {
        return at <= head ? Math.max(at, 0) : Math.max(at, tail) + more;
    }

    /** Types something where the cursor is, in place of what is selected, as if the user had. */
    void insert(String text) {
        endComposing();
        int from = Math.max(0, Math.min(getSelectionStart(), getSelectionEnd())), to = Math.max(from, Math.max(getSelectionStart(), getSelectionEnd()));
        getText().replace(from, to, text);
    }

    /** Keeps what an input method has written so far, and has it start anew. */
    void endComposing() {
        if (!isComposing()) return;
        BaseInputConnection.removeComposingSpans(getText());
        InputMethodManager keyboard = getContext().getSystemService(InputMethodManager.class);
        if (keyboard != null) keyboard.restartInput(this);
    }

    boolean isComposing() {
        return BaseInputConnection.getComposingSpanStart(getText()) >= 0;
    }

    /** Whether nobody but the app may know what is typed into it. */
    boolean isSecret() {
        return purpose == PASSWORD;
    }

    boolean isMultiline() {
        return multiline;
    }

    /** Selects from one byte of the text to another, counted in UTF-8. */
    void select(long from, long to) {
        silent = true;
        try {
            setSelection(offset(from), offset(to));
        } finally {
            silent = false;
        }
    }

    @Override protected void onSelectionChanged(int from, int to) {
        super.onSelectionChanged(from, to);
        // Android calls this while it is still making the view, and in the middle of a change of the text.
        if (node != null && !silent && !changing) tellSelection();
    }

    private void tellSelection() {
        if ((node.wants & Wire.WANTS_SELECT) == 0) return;
        int from = getSelectionStart(), to = getSelectionEnd();
        if (from >= 0 && to >= 0) node.send(Events.SELECT, bytes(Math.min(from, to)), bytes(Math.max(from, to)), 0, 0, 0, "");
    }

    /** How long the text up to a place is in UTF-8. */
    private int bytes(int at) {
        return getText().subSequence(0, at).toString().getBytes(java.nio.charset.StandardCharsets.UTF_8).length;
    }

    private int offset(long bytes) {
        CharSequence t = getText();
        int i = 0;
        for (long left = bytes; left > 0 && i < t.length(); ) {
            int c = Character.codePointAt(t, i);
            left -= c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
            i += Character.charCount(c);
        }
        return i;
    }

    /** The line with the cursor, from the corner of the view on. */
    Rect line() {
        android.text.Layout all = getLayout();
        if (all == null || getSelectionEnd() < 0) return new Rect(0, 0, getWidth(), getHeight());
        int at = all.getLineForOffset(getSelectionEnd()), up = getTotalPaddingTop() - getScrollY();
        return new Rect(0, Math.max(0, all.getLineTop(at) + up), getWidth(), Math.min(getHeight(), all.getLineBottom(at) + up));
    }

    void showKeyboard() {
        InputMethodManager keyboard = getContext().getSystemService(InputMethodManager.class);
        if (!readOnly && keyboard != null) keyboard.showSoftInput(this, 0);
    }

    @Override protected void onFocusChanged(boolean on, int direction, Rect from) {
        super.onFocusChanged(on, direction, from);
        node.focusChanged(on);
        if (!on) node.app.hideKeyboard();
    }

    static double[] measure(byte[] content, double room, Units units) {
        Wire in = new Wire(content);
        in.u8();
        in.u8();
        boolean multiline = in.flag();
        in.u8();
        in.u32();
        in.u32();
        TextStyle style = TextStyle.read(in);
        in.str();
        String text = in.str();
        // A line without letters still has the height of its font.
        double[] size = TextBlock.line(multiline ? text : "X", style, units).measure(multiline ? room : 1e9);
        size[0] = 160;
        return size;
    }
}
