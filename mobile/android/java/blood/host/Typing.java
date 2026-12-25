// Ported from nsh crates/nsh-platform-android/java/com/longbridge/nsh/InputBox.java (Apache-2.0,
// Copyright 2026 Longbridge), changed.
package blood.host;

import android.graphics.Matrix;
import android.graphics.RectF;
import android.icu.text.BreakIterator;
import android.text.InputType;
import android.text.Spanned;
import android.text.style.BackgroundColorSpan;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.CursorAnchorInfo;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * Lets the keyboard on the screen type into a node that draws its text itself, such as an editor or a
 * terminal. The app keeps the text, so the keyboard learns nothing of what is there already: it
 * says what it types and composes, and takes back single letters with the key for that.
 */
final class Typing extends BaseInputConnection {
    /** Each letter taken back is a key that the app hears of. One that asks for all there is must not hold up the app for long. */
    private static final int MOST = 1000;

    private final NodeView node;
    /** What is being composed, and not part of the text yet. */
    private String composing = "";
    /** What was typed last, as far as nothing else has happened since: keyboards take back what they know of. */
    private String latest = "";
    /** The keyboard wants to hear where the cursor is whenever it moves. */
    private boolean follows;

    Typing(NodeView node, EditorInfo info) {
        super(node, true);
        this.node = node;
        info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE;
        // In code and commands a keyboard must not change words. In a letter it may.
        info.inputType |= node.access.role == Access.TEXT_FIELD ? InputType.TYPE_TEXT_FLAG_CAP_SENTENCES | InputType.TYPE_TEXT_FLAG_AUTO_CORRECT : InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        info.imeOptions = EditorInfo.IME_ACTION_NONE | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI;
        // Not known: then keyboards move the cursor with the arrow keys.
        info.initialSelStart = info.initialSelEnd = -1;
    }

    /** Whether the node is typed into by another keyboard now, or by none. */
    private boolean over() {
        return node.typing != this || node.dead || node.off() || (node.wants & Wire.WANTS_TEXT) == 0;
    }

    boolean isComposing() {
        return !composing.isEmpty();
    }

    private void compose(String text, int from, int to) {
        composing = text;
        node.send(Events.COMPOSE, bytes(text, from), bytes(text, to), 0, 0, 0, text);
    }

    private static int bytes(String text, int at) {
        return text.substring(0, at).getBytes(StandardCharsets.UTF_8).length;
    }

    @Override public boolean setComposingText(CharSequence text, int cursor) {
        if (over()) return false;
        String s = text.toString();
        int from = cursor > 0 ? s.length() : 0, to = from;
        if (text instanceof Spanned) {
            // The part worked on has a background of its own.
            Spanned marked = (Spanned) text;
            for (BackgroundColorSpan part : marked.getSpans(0, marked.length(), BackgroundColorSpan.class)) {
                if (marked.getSpanEnd(part) - marked.getSpanStart(part) >= s.length()) continue;
                from = marked.getSpanStart(part);
                to = marked.getSpanEnd(part);
            }
        }
        if (!s.isEmpty() || !composing.isEmpty()) compose(s, from, to);
        node.app.flush();
        return true;
    }

    @Override public boolean commitText(CharSequence text, int cursor) {
        if (over()) return false;
        if (!composing.isEmpty()) compose("", 0, 0);
        type(text.toString());
        node.app.flush();
        return true;
    }

    /** The cursor may be anywhere now. */
    void forget() {
        latest = "";
    }

    /** Line breaks are the key for them, as a hardware keyboard has it. */
    private void type(String text) {
        text = text.replace("\r\n", "\n").replace('\r', '\n');
        latest += text;
        if (latest.length() > MOST) latest = latest.substring(latest.length() - MOST);
        for (int from = 0; from < text.length(); ) {
            int to = text.indexOf('\n', from);
            if (to == from) {
                node.app.pressKey(node, "Enter", 0);
                from++;
                continue;
            }
            if (to < 0) to = text.length();
            node.send(Events.TYPED, 0, 0, 0, 0, 0, text.substring(from, to));
            from = to;
        }
    }

    @Override public boolean finishComposingText() {
        if (over() || composing.isEmpty()) return true;
        String text = composing;
        compose("", 0, 0);
        type(text);
        node.app.flush();
        return true;
    }

    /** The text is the app's, so there is no part of it to take up again. */
    @Override public boolean setComposingRegion(int from, int to) { return true; }
    @Override public CharSequence getTextBeforeCursor(int n, int flags) { return ""; }
    @Override public CharSequence getTextAfterCursor(int n, int flags) { return ""; }
    @Override public CharSequence getSelectedText(int flags) { return null; }
    @Override public int getCursorCapsMode(int modes) { return 0; }
    @Override public boolean setSelection(int from, int to) { return true; }

    @Override public boolean deleteSurroundingText(int before, int after) {
        return delete(before, after, false);
    }

    @Override public boolean deleteSurroundingTextInCodePoints(int before, int after) {
        return delete(before, after, true);
    }

    /**
     * Keyboards count in the units of Java's texts, and the key takes back a whole letter: an emoji is one press and
     * two units or more. Of a letter that nobody has typed here nothing is known, and each counts as one.
     */
    private boolean delete(int before, int after, boolean points) {
        if (over()) return false;
        before = Math.min(before, MOST);
        while (before > 0) {
            before -= points ? latest.codePointCount(last(), latest.length()) : latest.length() - last();
            if (latest.isEmpty()) before--;
            back();
        }
        for (int i = 0; i < Math.min(after, MOST); i++) node.app.pressKey(node, "Delete", 0);
        node.app.flush();
        return true;
    }

    /** Where the last letter of {@link #latest} starts. */
    private int last() {
        BreakIterator letters = BreakIterator.getCharacterInstance(Locale.ROOT);
        letters.setText(latest);
        letters.last();
        return Math.max(0, letters.previous());
    }

    private void back() {
        latest = latest.substring(0, last());
        node.app.pressKey(node, "Backspace", 0);
    }

    @Override public boolean sendKeyEvent(KeyEvent e) {
        if (over()) return false;
        finishComposingText();
        String rest = e.getKeyCode() == KeyEvent.KEYCODE_DEL && e.getAction() == KeyEvent.ACTION_DOWN ? latest.substring(0, last()) : latest;
        node.app.dispatchKeyEvent(e);
        if (e.getKeyCode() == KeyEvent.KEYCODE_DEL) latest = rest;
        return true;
    }

    @Override public boolean performEditorAction(int action) {
        if (over()) return false;
        finishComposingText();
        forget();
        node.app.pressKey(node, "Enter", 0);
        node.app.flush();
        return true;
    }

    /** From the bar for editing that some keyboards have. */
    @Override public boolean performContextMenuAction(int id) {
        if (over()) return false;
        forget();
        if (id == android.R.id.paste || id == android.R.id.pasteAsPlainText) node.app.paste(node);
        else if (id == android.R.id.copy) node.app.pressKey(node, "c", Wire.CTRL);
        else if (id == android.R.id.cut) node.app.pressKey(node, "x", Wire.CTRL);
        else if (id == android.R.id.selectAll) node.app.pressKey(node, "a", Wire.CTRL);
        else return false;
        node.app.flush();
        return true;
    }

    // ---- where the cursor is ----

    @Override public boolean requestCursorUpdates(int mode) {
        follows = (mode & CURSOR_UPDATE_MONITOR) != 0;
        if ((mode & CURSOR_UPDATE_IMMEDIATE) != 0) tell();
        return true;
    }

    /** The app has put the cursor somewhere else. */
    void moved() {
        if (follows) tell();
    }

    private void tell() {
        RectF at = node.typesAt;
        InputMethodManager keyboard = node.getContext().getSystemService(InputMethodManager.class);
        if (at == null || keyboard == null) return;
        int[] corner = new int[2];
        node.getLocationOnScreen(corner);
        Matrix place = new Matrix();
        place.setTranslate(corner[0], corner[1]);
        CursorAnchorInfo.Builder b = new CursorAnchorInfo.Builder().setMatrix(place)
                .setInsertionMarkerLocation(at.left, at.top, at.bottom, at.bottom, CursorAnchorInfo.FLAG_HAS_VISIBLE_REGION);
        if (!composing.isEmpty()) b.setComposingText(0, composing);
        keyboard.updateCursorAnchorInfo((View) node, b.build());
    }
}
