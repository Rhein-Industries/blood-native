package blood.host;

import android.content.Context;
import android.graphics.Rect;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.Spanned;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.KeyEvent;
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
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) {
                String now = s.toString();
                // Also said of an edit that was turned down.
                if (now.equals(told)) return;
                told = now;
                if (!silent) node.send(Events.TEXT, 0, 0, 0, 0, 0, now);
            }
        });
        setOnEditorActionListener((v, action, key) -> {
            if (multiline) return false;
            // A hardware key comes once down and once up.
            if (key == null || (key.getAction() == KeyEvent.ACTION_DOWN && key.getRepeatCount() == 0)) node.send(Events.SUBMIT);
            return true;
        });
    }

    /** Lets the user neither change a field that is only for reading nor go past its length. */
    private CharSequence filter(CharSequence source, int start, int end, Spanned dest, int from, int to) {
        if (silent) return null;
        if (readOnly) return dest.subSequence(from, to);
        if (maxLen <= 0) return null;
        int room = maxLen - (Character.codePointCount(dest, 0, dest.length()) - Character.codePointCount(dest, from, to));
        if (room <= 0) return "";
        if (Character.codePointCount(source, start, end) <= room) return null;
        return source.subSequence(start, Character.offsetByCodePoints(source, start, room));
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
            setTypeface(Fonts.find(units.context, style.family, style.weight, style.italic));
            setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, units.textPx(style.size));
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
            write(text);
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

    /** Puts the app's text in, touching only the part that differs and leaving the cursor between the same letters. */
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

    boolean isMultiline() {
        return multiline;
    }

    /** Selects from one byte of the text to another, counted in UTF-8. */
    void select(long from, long to) {
        setSelection(offset(from), offset(to));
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

    void showKeyboard() {
        InputMethodManager keyboard = getContext().getSystemService(InputMethodManager.class);
        if (!readOnly && keyboard != null) keyboard.showSoftInput(this, 0);
    }

    void hideKeyboard() {
        InputMethodManager keyboard = getContext().getSystemService(InputMethodManager.class);
        if (keyboard != null) keyboard.hideSoftInputFromWindow(getWindowToken(), 0);
    }

    @Override protected void onFocusChanged(boolean on, int direction, Rect from) {
        super.onFocusChanged(on, direction, from);
        node.focusChanged(on);
        if (!on) hideKeyboard();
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
