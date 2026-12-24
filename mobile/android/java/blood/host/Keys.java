// Ported from nsh crates/nsh-platform-android/src/keymap.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
package blood.host;

import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.View;

/** Names of hardware keys, the same as on the other platforms: those of the web. */
final class Keys {
    private Keys() {}

    /** The name of the key, or the character it types; null if it has neither or belongs to the system. */
    static String name(KeyEvent e) {
        int code = e.getKeyCode();
        if (code >= KeyEvent.KEYCODE_F1 && code <= KeyEvent.KEYCODE_F12) return "F" + (code - KeyEvent.KEYCODE_F1 + 1);
        switch (code) {
            case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_NUMPAD_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER: return "Enter";
            case KeyEvent.KEYCODE_TAB: return "Tab";
            case KeyEvent.KEYCODE_ESCAPE: return "Escape";
            case KeyEvent.KEYCODE_DEL: return "Backspace";
            case KeyEvent.KEYCODE_FORWARD_DEL: return "Delete";
            case KeyEvent.KEYCODE_INSERT: return "Insert";
            case KeyEvent.KEYCODE_DPAD_UP: return "ArrowUp";
            case KeyEvent.KEYCODE_DPAD_DOWN: return "ArrowDown";
            case KeyEvent.KEYCODE_DPAD_LEFT: return "ArrowLeft";
            case KeyEvent.KEYCODE_DPAD_RIGHT: return "ArrowRight";
            case KeyEvent.KEYCODE_MOVE_HOME: return "Home";
            case KeyEvent.KEYCODE_MOVE_END: return "End";
            case KeyEvent.KEYCODE_PAGE_UP: return "PageUp";
            case KeyEvent.KEYCODE_PAGE_DOWN: return "PageDown";
            case KeyEvent.KEYCODE_SHIFT_LEFT: case KeyEvent.KEYCODE_SHIFT_RIGHT: return "Shift";
            case KeyEvent.KEYCODE_CTRL_LEFT: case KeyEvent.KEYCODE_CTRL_RIGHT: return "Control";
            case KeyEvent.KEYCODE_ALT_LEFT: case KeyEvent.KEYCODE_ALT_RIGHT: return "Alt";
            case KeyEvent.KEYCODE_META_LEFT: case KeyEvent.KEYCODE_META_RIGHT: return "Meta";
            case KeyEvent.KEYCODE_MENU: return "ContextMenu";
            case KeyEvent.KEYCODE_CAPS_LOCK: return "CapsLock";
            case KeyEvent.KEYCODE_SCROLL_LOCK: return "ScrollLock";
            case KeyEvent.KEYCODE_NUM_LOCK: return "NumLock";
            case KeyEvent.KEYCODE_SYSRQ: return "PrintScreen";
            case KeyEvent.KEYCODE_BREAK: return "Pause";
            default: return character(e);
        }
    }

    /** What the key types, even while modifiers are held that keep it from typing. */
    private static String character(KeyEvent e) {
        int meta = e.getMetaState();
        int shifts = KeyEvent.META_SHIFT_MASK | KeyEvent.META_CAPS_LOCK_ON | KeyEvent.META_NUM_LOCK_ON;
        for (int held : new int[] {meta, meta & ~(KeyEvent.META_CTRL_MASK | KeyEvent.META_META_MASK), meta & shifts, 0}) {
            int c = e.getUnicodeChar(held);
            // An accent that waits for its letter is no key of its own.
            if ((c & KeyCharacterMap.COMBINING_ACCENT) != 0) return null;
            if (c == 0 || Character.isISOControl(c)) continue;
            // On a Greek or Russian keyboard, Ctrl and the key with C on it is still Ctrl+C.
            String latin = c >= 128 && (meta & (KeyEvent.META_CTRL_MASK | KeyEvent.META_ALT_MASK | KeyEvent.META_META_MASK)) != 0 ? latin(e.getKeyCode()) : null;
            return latin != null ? latin : new String(Character.toChars(c));
        }
        return null;
    }

    private static String latin(int code) {
        if (code >= KeyEvent.KEYCODE_A && code <= KeyEvent.KEYCODE_Z) return String.valueOf((char) ('a' + code - KeyEvent.KEYCODE_A));
        if (code >= KeyEvent.KEYCODE_0 && code <= KeyEvent.KEYCODE_9) return String.valueOf((char) ('0' + code - KeyEvent.KEYCODE_0));
        return null;
    }

    /** What the key types without modifiers, or nothing. */
    static String base(KeyEvent e) {
        int c = e.getUnicodeChar(0);
        return c == 0 || (c & KeyCharacterMap.COMBINING_ACCENT) != 0 || Character.isISOControl(c) ? "" : new String(Character.toChars(c));
    }

    /** What the key types with the modifiers that are held, or 0. An accent that waits for its letter has {@link KeyCharacterMap#COMBINING_ACCENT}. */
    static int typed(KeyEvent e) {
        if ((e.getMetaState() & (KeyEvent.META_CTRL_ON | KeyEvent.META_META_ON)) != 0) return 0;
        int c = e.getUnicodeChar(e.getMetaState());
        return Character.isISOControl(c & KeyCharacterMap.COMBINING_ACCENT_MASK) ? 0 : c;
    }

    /** Places on the keyboard as the web names them, by the numbers that Linux gives them. */
    private static final String[] PLACES = new String[128];

    static {
        String all = "1 Escape Digit1 Digit2 Digit3 Digit4 Digit5 Digit6 Digit7 Digit8 Digit9 Digit0 Minus Equal Backspace"
                + " Tab KeyQ KeyW KeyE KeyR KeyT KeyY KeyU KeyI KeyO KeyP BracketLeft BracketRight Enter"
                + " ControlLeft KeyA KeyS KeyD KeyF KeyG KeyH KeyJ KeyK KeyL Semicolon Quote Backquote"
                + " ShiftLeft Backslash KeyZ KeyX KeyC KeyV KeyB KeyN KeyM Comma Period Slash ShiftRight"
                + " NumpadMultiply AltLeft Space CapsLock F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 NumLock ScrollLock"
                + " Numpad7 Numpad8 Numpad9 NumpadSubtract Numpad4 Numpad5 Numpad6 NumpadAdd Numpad1 Numpad2 Numpad3 Numpad0 NumpadDecimal"
                + " 86 IntlBackslash F11 F12 96 NumpadEnter ControlRight NumpadDivide PrintScreen AltRight"
                + " 102 Home ArrowUp PageUp ArrowLeft ArrowRight End ArrowDown PageDown Insert Delete"
                + " 119 Pause 125 MetaLeft MetaRight ContextMenu";
        int at = 0;
        for (String name : all.split(" ")) {
            if (Character.isDigit(name.charAt(0))) at = Integer.parseInt(name); else PLACES[at++] = name;
        }
    }

    /** The key's place on the keyboard, whatever the layout has there, or nothing if that is not known. */
    static String place(KeyEvent e) {
        int at = e.getScanCode(), code = e.getKeyCode();
        if (at > 0) return at < PLACES.length && PLACES[at] != null ? PLACES[at] : "";
        // Keys that no keyboard sent: Android's own names are those of an American keyboard.
        String latin = latin(code);
        if (latin == null) return code == KeyEvent.KEYCODE_SPACE ? "Space" : "";
        return (Character.isDigit(latin.charAt(0)) ? "Digit" : "Key") + latin.toUpperCase(java.util.Locale.ROOT);
    }

    static boolean isModifier(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_SHIFT_LEFT: case KeyEvent.KEYCODE_SHIFT_RIGHT: case KeyEvent.KEYCODE_CTRL_LEFT: case KeyEvent.KEYCODE_CTRL_RIGHT:
            case KeyEvent.KEYCODE_ALT_LEFT: case KeyEvent.KEYCODE_ALT_RIGHT: case KeyEvent.KEYCODE_META_LEFT: case KeyEvent.KEYCODE_META_RIGHT:
            case KeyEvent.KEYCODE_CAPS_LOCK: case KeyEvent.KEYCODE_NUM_LOCK: case KeyEvent.KEYCODE_SCROLL_LOCK: case KeyEvent.KEYCODE_FUNCTION: return true;
            default: return false;
        }
    }

    /** The way that an arrow points, as Android names it, or 0 for another key. */
    static int way(String name) {
        switch (name) {
            case "ArrowUp": return View.FOCUS_UP;
            case "ArrowDown": return View.FOCUS_DOWN;
            case "ArrowLeft": return View.FOCUS_LEFT;
            case "ArrowRight": return View.FOCUS_RIGHT;
            default: return 0;
        }
    }

    /** Whether the key is one of a remote control or a game pad and not of a keyboard. */
    static boolean isRemote(KeyEvent e) {
        InputDevice from = e.getDevice();
        if (from != null) return from.getKeyboardType() != InputDevice.KEYBOARD_TYPE_ALPHABETIC;
        return e.isFromSource(InputDevice.SOURCE_DPAD) && !e.isFromSource(InputDevice.SOURCE_KEYBOARD);
    }

    static int mods(int meta) {
        return ((meta & KeyEvent.META_SHIFT_ON) != 0 ? Wire.SHIFT : 0) | ((meta & KeyEvent.META_CTRL_ON) != 0 ? Wire.CTRL : 0)
                | ((meta & KeyEvent.META_ALT_ON) != 0 ? Wire.ALT : 0) | ((meta & KeyEvent.META_META_ON) != 0 ? Wire.SUPER : 0);
    }
}
