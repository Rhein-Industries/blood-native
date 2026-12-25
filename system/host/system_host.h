/* What the package `system` needs from a platform. One implementation per platform: linux*.c for GTK 4
 * and D-Bus, macos*.m for AppKit, windows*.c for Win32 and WinRT, apple*.m for what macOS and iOS share, and
 * mobile/ios/uikit_*.m for UIKit. none.c is for the platforms that have none yet and says so to every request. provide.c is
 * the same everywhere.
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
 * Every request gets one answer, also when a later one with the same tag took its place. What a system
 * cannot do is answered with FAILED and BN_NO_UNAVAILABLE, never with silence or a DONE that is not true.
 *
 * Places on the screen are in points, x to the right and y down, from one corner that all displays share: the
 * top left one of the main display, or of all of them together on X11. */
#ifndef BN_SYSTEM_HOST_H
#define BN_SYSTEM_HOST_H
#include <stddef.h>
#include <stdint.h>

/* Starts the app `id`, called `name`, before there is a window. `args` is texts: what it was started
 * with. Returns 1 to go on, 0 if an app with this id runs already, which was told and came to the
 * front (only if `single` is 1), and 2 without a display. */
uint32_t bn_sys_start(const uint8_t *id, size_t id_len, const uint8_t *name, size_t name_len, uint32_t single,
                      const uint8_t *args, size_t args_len);
/* The displays there are now, as "displays" below. Writes what fits into `cap` bytes and returns how many
 * they are. Called between bn_sys_start and the first window, too. */
size_t bn_sys_displays(uint8_t *out, size_t cap);
/* bn_open made the window, which does not show yet. `place` is its mode, 0 normal, 1 maximized, 2 full
 * screen, and the place of its top left corner, x and y, NaN for the system's choice. From here on the host
 * tells of WINDOW and DISPLAYS: once now, and at every change. */
void bn_sys_opened(const double *place, size_t len);
/* The width and height the window has when it does not fill the screen, its mode, and its x and y in the
 * normal mode, NaN where the system does not say them. Still known after it closed. */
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

/* For a program around the app that is not written in Blood. `take` is asked first about every request,
 * with its bytes as below, on the main thread. It returns 1 for one that it answers itself, now or later,
 * from any thread: an event as below with the same tag, given to bn_post("system", ...). NULL ends that.
 * Whatever else has to reach the app goes the same way, such as LAUNCHED with a link among the
 * arguments. */
void bn_sys_provide(uint32_t (*take)(const uint8_t *ask, size_t len, void *data), void *data);
/* Whether `take` took it. For Blood. */
uint32_t bn_sys_offer(const uint8_t *ask, size_t len);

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
    /* text path; flag "say where it went": then FILES with that one path, where the system says it, else DONE */
    BN_ASK_TRASH = 5,
    BN_ASK_OPEN_URL = 6,  /* text URL, one that is safe to open: Blood refuses `file:` and the like */
    /* text title, text, texts buttons, u32 cancel button, u32 preferred one; flag "field", and if it is 1 text
     * content, text shown while it is empty, flag "hidden", flag "needed"; u32 the button that loses something; flag "as a list of
     * actions", for systems that have those; flag, and if it is 1 the f64 x, y, width and height it points at; flag "the
     * content is selected" -> CHOSEN */
    BN_ASK_ALERT = 7,
    BN_ASK_COPY = 8,      /* text, flag, and if it is 1 text HTML */
    BN_ASK_COPY_IMAGE = 9, /* u32 length, the bytes of an image file */
    BN_ASK_COPY_FILES = 10, /* texts paths */
    BN_ASK_PASTE = 11,       /* -> TEXT */
    BN_ASK_PASTE_IMAGE = 12, /* -> IMAGE */
    BN_ASK_PASTE_FILES = 13, /* -> FILES */
    BN_ASK_HAS_TEXT = 14,    /* -> HAS */
    BN_ASK_HAS_IMAGE = 15,   /* -> HAS */
    /* text title, body, flag silent, text sound file, a count and so many buttons, each text id, label; text
     * picture, a path or empty; f64 when to show it, in milliseconds since 1970, or 0. The tag names the notification: another one with the same tag takes its place. */
    BN_ASK_NOTIFY = 16,
    BN_ASK_WITHDRAW = 17,
    BN_ASK_WITHDRAW_ALL = 18,
    BN_ASK_BADGE = 19, /* u32 */
    /* text icon, tooltip, title, flag "takes clicks", flag "tells opening", a menu; the title again for a
     * system that shows it in colors: flag "left of the icon", a count and so many parts, each a text, a flag and, if it is
     * 1, u32 0xRRGGBBAA. The tag names the icon. */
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
    BN_ASK_ATTENTION = 31, /* flag on, flag critical. Ends by itself once the window has the keyboard. */
    /* u8: 0 a mode, with u8 mode; 1 minimize; 2 back from the dock, to the front, in the mode it had; 3 bounds,
     * with x, y, width and height, each a flag and, if it is 1, an f64, then flag animated; 4 a placement,
     * with u8 mode, f64 width, height, x and y as in 3; 5 the middle of a display, with text its id, empty for
     * the one it is on. Sizes are those of bn_open. A placement is fitted to the displays already and is
     * DONE also where the system chooses the place; 3 with an x or a y, and 5, fail there. Both 3 and 5 take a
     * window out of a mode that fills the screen. 5 fails with MISSING for a display that is not there. */
    BN_ASK_WINDOW_CHANGE = 32,
    /* What plays, all that is known of it: flag, and if it is 1 text title, and artist and album, each a flag
     * and, if it is 1, a text; u8 0 stopped, 1 playing, 2 paused; u8 of the controls the app answers to: 1
     * play, 2 pause, 4 stop. Nothing at all takes it away. */
    BN_ASK_MEDIA = 33,
    BN_ASK_COLOR = 34, /* a color from anywhere on the screen -> COLOR */
    /* text title, text, URL, each may be empty; texts paths; flag, and if it is 1 the f64 x, y, width and
     * height in the window's content of what the sheet points at -> SHARE_ENDED */
    BN_ASK_SHARE = 35,
    /* The address that the person can go on with on another device: flag, and if it is 1 text. One that comes
     * from there is told as LAUNCHED. */
    BN_ASK_HANDOFF = 36,
    BN_ASK_DOCK_MENU = 37, /* a menu, empty to take it away: more items for the menu of the app's icon */
    /* Pictures from a dialog: u32 how many at most; u32 the most pixels on the longer side, 0 for any; a flag and,
     * if it is 1, f64 the quality of a JPEG; flag "keep the format". All are turned upright. -> PICTURES */
    BN_ASK_PICTURES = 38,
    BN_ASK_PERFORM = 39, /* text: the role of a menu item, which is done as if that had been chosen */
    /* The app starts when the person logs in: u8 0 only ask, 1 no, 2 yes -> AUTOSTART. Linux never gets it. */
    BN_ASK_AUTOSTART = 40,
    /* What the app opens: texts schemes; a count and so many kinds of files, each text name, texts extensions, flag
     * "folders". Only Windows gets it. */
    BN_ASK_LINKS = 41,
    BN_ASK_COPY_DATA = 42,  /* a count and so many, each text MIME type, u32 length, the bytes */
    BN_ASK_PASTE_DATA = 43, /* text MIME type -> DATA */
    BN_ASK_PUSH = 44, /* flag: takes what servers send, or no longer -> PUSH_READY, or DONE for no longer */
    BN_ASK_PUSH_DONE = 45, /* the work with the tag of a PUSHED is done: u8 0 nothing was new, 1 something was, 2 it failed */
    /* How notifications of others show while the app is in front: text their thread, or empty for all without a
     * setting; flag, and if it is 1 u8 of BN_SHOW_*. None takes the setting back. */
    BN_ASK_IN_FRONT = 46,
    BN_ASK_WITHDRAW_THREAD = 47, /* text: the thread whose notifications of others go */
    /* The message box with this tag goes, and is answered with CHOSEN and no button before this is with DONE. MISSING if
     * it is not open. */
    BN_ASK_CLOSE_ALERT = 48,
};

/* A menu is a count and so many entries, each after the submenu it is in:
 *   u32 number, which an entry keeps from one menu to the next; u32 number of its submenu or 0;
 *   u8 kind: 0 action, 1 submenu, 2 separator, 3 heading;
 *   text label, in which the host puts the app's name for "%{app}" if there is a role; text id, role; flag disabled; u8 0 without a check mark, 1 off, 2 on; flag radio;
 *   text icon, text name of a symbol of Apple's, text second line; keys.
 * Keys are u8 modifiers, 1 Control, 2 Alt, 4 Shift, 8 Super or Command, and a text: the character the key
 * types without Shift, or enter, escape, tab, backspace, delete, insert, space, up, down, left, right,
 * home, end, pageup, pagedown, print, f1 to f24. An empty text for no keys. */

enum {
    BN_TELL_DONE = 1,
    BN_TELL_FAILED = 2, /* u8 BN_NO_*, text why */
    BN_TELL_FILES = 3,  /* texts paths; none if the person cancelled */
    BN_TELL_CHOSEN = 4, /* u32 button or BN_SYS_NONE, text what is in the field */
    BN_TELL_TEXT = 5,   /* flag, and if it is 1 what COPY has */
    BN_TELL_IMAGE = 6,  /* flag, and if it is 1 what COPY_IMAGE has */
    BN_TELL_HAS = 7,    /* flag */
    /* flag on; flag "waits for the person to allow it", which may be left out. Made in Blood where the setting is a file */
    BN_TELL_AUTOSTART = 8,
    BN_TELL_RECENT = 9, /* a count and so many files, each text path, MIME type, f64 milliseconds since 1970 */
    BN_TELL_SHORTCUT_READY = 10, /* text: the keys as people read them */
    BN_TELL_NOTICE_PRESSED = 11, /* text: the button's id, empty for the notification itself */
    BN_TELL_NOTICE_CLOSED = 12,
    /* flag, and if it is 1 f64 x, y, width and height of the icon on the screen; no width and no height if
     * only the place of the pointer is known */
    BN_TELL_TRAY_CLICKED = 13,
    BN_TELL_TRAY_OPENS = 14,
    BN_TELL_MENU_CHOSEN = 15, /* text id, text role */
    BN_TELL_SHORTCUT_PRESSED = 16,
    BN_TELL_LAUNCHED = 17, /* texts arguments, flag, and if it is 1 text the folder it was started in */
    /* These two are made in Blood out of 17, but on phones, where the system itself says which it is. */
    BN_TELL_LINK = 18, /* text URL */
    BN_TELL_OPEN = 19, /* text path */
    BN_TELL_MAY_NOTIFY = 20, /* text: default (not asked yet), granted, denied or unavailable */
    BN_TELL_MEDIA = 21, /* u8 0 play, 1 pause, 2 stop; only what the app answers to */
    BN_TELL_COLOR = 22, /* flag, and if it is 1 u32 0xRRGGBBAA; 0 if the person cancelled */
    BN_TELL_SHARE_ENDED = 23, /* flag shared, text the app it went to, empty if not known */
    BN_TELL_SHARED = 24, /* another app shared to this one: text, text subject */
    BN_TELL_PICTURES = 25, /* a count and so many, each text path, name, MIME type, u32 width, u32 height */
    BN_TELL_DATA = 26, /* text MIME type, flag, and if it is 1 u32 length, the bytes */
    BN_TELL_PUSH_READY = 27, /* text: the token that servers reach this device with */
    /* u8 BN_PUSH_*; text id, thread, data as JSON. With a tag if the app has work to do and says so with PUSH_DONE. */
    BN_TELL_PUSHED = 28,
    BN_TELL_STARTED_BY = 29, /* text: why the system itself started the app, as JSON */
    /* u8 mode; f64 width, height, then x and y, each a flag and, if it is 1, an f64: a placement as in
     * bn_sys_window. flag minimized, visible, focused. flag, and if it is 1 the f64 x, y, width and height that
     * it takes up on the screen now, title bar included. text id of the display that has most of it. f64
     * pixels in a point. Moving and sizing is told once the window rests, the rest at once. */
    BN_TELL_WINDOW = 30,
    BN_TELL_DISPLAYS = 31, /* displays */
};

enum { BN_PUSH_ARRIVED, BN_PUSH_PRESSED, BN_PUSH_WORK };
enum { BN_SHOW_BANNER = 1, BN_SHOW_LIST = 2, BN_SHOW_SOUND = 4, BN_SHOW_BADGE = 8 };

/* Displays are a count and so many, the main one first: text id, the same the next time the app starts; text
 * name; f64 x, y, width, height; the same four for the part that windows use, without menu bar, dock and
 * taskbar; flag main; f64 pixels in a point; f64 frames in a second, 0 if not known; a count and so many parts
 * that a camera covers, each f64 x, y, width, height. */

/* Why a request failed. */
enum {
    BN_NO_BROKEN = 0,      /* anything else */
    BN_NO_UNAVAILABLE = 1, /* this system, or what runs on it now, has no such thing */
    BN_NO_DENIED = 2,      /* the person or the system said no */
    BN_NO_INVALID = 3,     /* the request makes no sense */
    BN_NO_MISSING = 4,     /* what it is about is not there */
    BN_NO_WITHDRAWN = 5,   /* the app took it back before it was done */
};
#endif
