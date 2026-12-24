/* What the package `system` needs from a platform. One implementation per platform: linux*.c for GTK 4
 * and D-Bus. none.c is for the platforms that have none yet and says so to every request.
 *
 * Everything is called on the main thread, and nothing waits for the person or for another program,
 * except bn_sys_start. A request comes as bytes with bn_sys_ask. Its answer goes to the app with
 * bn_post("system", ...) of desktop/host/native_host.h, then or later, and so does whatever happens by
 * itself.
 *
 * Bytes are little-endian. A text is its length as u32 and its bytes in UTF-8; "texts" is a count as
 * u32 and so many texts; a flag is a u8 of 0 or 1. Every request and event starts with its kind as u8
 * and its tag as text. The same layout is written and read in system/wire.blood.
 *
 * Every request gets one answer, also when a later one with the same tag took its place. */
#ifndef BN_SYSTEM_HOST_H
#define BN_SYSTEM_HOST_H
#include <stddef.h>
#include <stdint.h>

/* Starts the app `id`, called `name`, before there is a window. `args` is texts: what it was started
 * with. Returns 1 to go on, 0 if an app with this id runs already, which was told and came to the
 * front (only if `single` is 1), and 2 without a display. */
uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single,
                      const uint8_t *args, size_t args_len);
/* The width and height of the largest screen in points, or 0 where that is not known. */
void bn_sys_screen(double *size, size_t len);
/* bn_open made the window. Gives it the mode: 0 normal, 1 maximized, 2 full screen. */
void bn_sys_opened(uint32_t mode);
/* The width and height the window has when it does not fill the screen, and its mode. Still known after
 * it closed. */
void bn_sys_window(double *place, size_t len);
void bn_sys_ask(const uint8_t *bytes, size_t len);
/* The app has worked off what it was given, and its requests were handed over. `waiting` is whether there
 * are posts it was not given yet. */
void bn_sys_settled(uint32_t waiting);
/* The window is gone. Takes back what would outlive the app, such as tray icons. */
void bn_sys_stop(void);
/* Whether any app opens this kind of content, `text/plain` or `x-scheme-handler/myapp`. */
uint32_t bn_sys_opens(const uint8_t *kind, size_t len);
/* A desktop entry in this folder changed. */
void bn_sys_refresh(const uint8_t *folder, size_t len);

/* The package `desktop` has this one, in desktop/host/post.c. */
void bn_post(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len);

/* No button. */
#define BN_SYS_NONE 0xffffffffu

/* What follows the tag. Each is answered with DONE or FAILED unless it says otherwise. */
enum {
    /* A dialog: text title, button, folder and file name, each empty for the system's choice; a count and
     * so many filters, each a text and texts of extensions without dots. OPEN goes on with the flags
     * "folders" and "several". -> FILES */
    BN_ASK_OPEN = 1,
    BN_ASK_SAVE = 2,
    BN_ASK_OPEN_PATH = 3, /* text path */
    BN_ASK_REVEAL = 4,    /* text path */
    BN_ASK_TRASH = 5,     /* text path */
    BN_ASK_OPEN_URL = 6,  /* text URL, one that is safe to open: Blood refuses `file:` and the like */
    BN_ASK_ALERT = 7,     /* text title, text, texts buttons, u32 cancel button, u32 preferred one -> CHOSEN */
    BN_ASK_COPY = 8,      /* text, flag, and if it is 1 text HTML */
    BN_ASK_COPY_IMAGE = 9, /* u32 length, the bytes of an image file */
    BN_ASK_COPY_FILES = 10, /* texts paths */
    BN_ASK_PASTE = 11,       /* -> TEXT */
    BN_ASK_PASTE_IMAGE = 12, /* -> IMAGE */
    BN_ASK_PASTE_FILES = 13, /* -> FILES */
    BN_ASK_HAS_TEXT = 14,    /* -> HAS */
    BN_ASK_HAS_IMAGE = 15,   /* -> HAS */
    /* text title, body, flag silent, text sound file, a count and so many buttons, each text id, label. The
     * tag names the notification: another one with the same tag takes its place. */
    BN_ASK_NOTIFY = 16,
    BN_ASK_WITHDRAW = 17,
    BN_ASK_WITHDRAW_ALL = 18,
    BN_ASK_BADGE = 19, /* u32 */
    /* text icon, tooltip, title, flag "takes clicks", flag "tells opening", a menu. The tag names the icon. */
    BN_ASK_TRAY = 20,
    BN_ASK_NO_TRAY = 21,
    BN_ASK_MENU_BAR = 22, /* a menu, empty to take it away */
    BN_ASK_SHORTCUT = 23, /* keys, text what it does -> SHORTCUT_READY */
    BN_ASK_NO_SHORTCUT = 24,
    BN_ASK_KEEP_AWAKE = 25, /* text why, flag "computer", flag "screen" */
    BN_ASK_LET_SLEEP = 26,
    BN_ASK_RECENT = 27, /* u8: 0 nothing, 1 add, with text path and MIME type, 2 forget, with text path, 3 clear -> RECENT */
    BN_ASK_WINDOW = 28, /* flag: to the front, or hidden */
    BN_ASK_MAY_NOTIFY = 29, /* flag "ask the person, unless they were asked before" -> MAY_NOTIFY */
    /* On the app's icon: u8 0 none, 1 running, 2 paused, 3 failed; flag "share known"; f64 share from 0 to 1. */
    BN_ASK_PROGRESS = 30,
    BN_ASK_ATTENTION = 31, /* flag. Ends by itself once the window has the keyboard. */
};

/* A menu is a count and so many entries, each after the submenu it is in:
 *   u32 number, which an entry keeps from one menu to the next; u32 number of its submenu or 0;
 *   u8 kind: 0 action, 1 submenu, 2 separator, 3 heading;
 *   text label, id, role; flag disabled; u8 0 without a check mark, 1 off, 2 on; flag radio;
 *   text icon; keys.
 * Keys are u8 modifiers, 1 Control, 2 Alt, 4 Shift, 8 Super or Command, and a text: the character the key
 * types without Shift, or enter, escape, tab, backspace, delete, insert, space, up, down, left, right,
 * home, end, pageup, pagedown, print, f1 to f24. An empty text for no keys. */

enum {
    BN_TELL_DONE = 1,
    BN_TELL_FAILED = 2, /* text why */
    BN_TELL_FILES = 3,  /* texts paths; none if the person cancelled */
    BN_TELL_CHOSEN = 4, /* u32 button or BN_SYS_NONE */
    BN_TELL_TEXT = 5,   /* flag, and if it is 1 what COPY has */
    BN_TELL_IMAGE = 6,  /* flag, and if it is 1 what COPY_IMAGE has */
    BN_TELL_HAS = 7,    /* flag */
    /* 8 is made in Blood. */
    BN_TELL_RECENT = 9, /* a count and so many files, each text path, MIME type, f64 milliseconds since 1970 */
    BN_TELL_SHORTCUT_READY = 10, /* text: the keys as people read them */
    BN_TELL_NOTICE_PRESSED = 11, /* text: the button's id, empty for the notification itself */
    BN_TELL_NOTICE_CLOSED = 12,
    BN_TELL_TRAY_CLICKED = 13,
    BN_TELL_TRAY_OPENS = 14,
    BN_TELL_MENU_CHOSEN = 15, /* text id, text role */
    BN_TELL_SHORTCUT_PRESSED = 16,
    BN_TELL_LAUNCHED = 17, /* texts arguments, flag, and if it is 1 text the folder it was started in */
    /* 18 and 19 are made in Blood out of 17. */
    BN_TELL_MAY_NOTIFY = 20, /* text: default (not asked yet), granted, denied or unavailable */
    BN_TELL_PLACED = 30, /* f64 width, height, mode, as in bn_sys_window: after the window changed */
};
#endif
