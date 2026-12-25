/* Shared by the files of the Windows implementation of system_host.h. */
#ifndef BN_SYSTEM_WINDOWS_H
#define BN_SYSTEM_WINDOWS_H
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef COBJMACROS
#define COBJMACROS
#endif
#include "system_host.h"
#include <windows.h>
#include <ole2.h>
#include <shobjidl.h>

/* The package `desktop` has these, in desktop/host/win32.c and win32_control.c. */
HWND bn_window(void);
void bn_show_window(BOOL on);
void bn_reopened(void);
int bn_lies(RECT *usual);
void bn_lay(int mode, const RECT *usual);
ULONG_PTR bn_styles_on(void); /* what is made until bn_styles_off has the looks of today's Windows */
void bn_styles_off(ULONG_PTR cookie);

/* --- windows.c: bytes, texts, threads --- */

void *alloc(size_t n); /* zeros, never NULL */
char *copy_text(const char *s);
WCHAR *copy_wide(const WCHAR *s);
WCHAR *wide(const char *s);       /* the caller frees these two */
char *narrow(const WCHAR *s);
WCHAR *joined(const WCHAR *a, ...); /* texts up to NULL, one behind the other */

/* Reads a request. What is missing reads as nothing. */
typedef struct {
    const uint8_t *at, *end;
} In;
uint8_t in_u8(In *in);
uint32_t in_u32(In *in);
double in_f64(In *in);
const uint8_t *in_part(In *in, size_t *len); /* bytes with their length */
char *in_text(In *in); /* the caller frees these */
WCHAR *in_wide(In *in);
WCHAR **in_wides(In *in); /* up to NULL */
void free_wides(WCHAR **all);

/* Writes an event. `tell` sends it and frees it. From any thread. */
typedef struct {
    uint8_t *p;
    size_t len, room;
} Out;
Out event(uint8_t kind, const char *tag);
void out_u8(Out *o, uint8_t x);
void out_u32(Out *o, uint32_t x);
void out_f64(Out *o, double x);
void out_bytes(Out *o, const void *bytes, size_t len);
void out_text(Out *o, const char *text);
void out_wide(Out *o, const WCHAR *text);
void out_rect(Out *o, const double r[4]);
void tell(Out *o);
void done(const char *tag);
/* `reason` is a BN_NO_*. */
void failed(const char *tag, uint8_t reason, const char *format, ...);
/* Fails with what Windows says of the error `hr`. */
void failed_with(const char *tag, HRESULT hr);

/* Carries out a request on a thread of its own, where dialogs may take their time. `owner` is the app's window, if it can
 * be seen. */
typedef void (*Job)(uint8_t kind, const char *tag, In *in, HWND owner);
void on_thread(Job job, uint8_t kind, const char *tag, const In *in);

/* The app's id and name. */
extern WCHAR *app_id, *app_name;
/* The file it runs from, as it was at the start. */
extern WCHAR *program;
BOOL is_package(void); /* it came as an MSIX package, which says for it what others write into the registry */

/* A window of this package that nobody sees. It is there before that of the app, and as long as the app runs. */
extern HWND helper;
enum {
    MSG_TRAY = WM_APP + 0x51, /* the user did something with a tray icon; the high word of l is its number */
    MSG_MENU,                 /* the menu of the tray icon with the number w is to open now */
};
enum { TIMER_REST = 1, TIMER_DISPLAYS, TIMER_TRAY };

/* A function of a library that may not be there. */
FARPROC of_library(const WCHAR *library, const char *name);

/* --- the registry, below HKEY_CURRENT_USER --- */

WCHAR *registry_text(const WCHAR *key, const WCHAR *name); /* NULL if there is none; the caller frees it */
LSTATUS set_registry_text(const WCHAR *key, const WCHAR *name, const WCHAR *text);
void delete_registry_key(const WCHAR *key); /* with all that is in it */

/* --- paths: windows_files.c --- */

/* Writes a path the way Explorer does: with `\`, and without the `\\?\` before it that only programs know. FALSE if
 * the path would then name something else, or if it is one of a device. */
BOOL as_explorer(WCHAR *path);
/* Whether two paths are the same to Windows. */
BOOL same_path(const WCHAR *a, const WCHAR *b);

/* What IFileOperation tells while it deletes: whether an item would go past the Recycle Bin, which is refused, and
 * where one went that did not. `went` is the caller's to free. */
typedef struct {
    IFileOperationProgressSink face;
    BOOL refused;
    WCHAR *went;
} TrashSink;
void trash_sink(TrashSink *s);

/* --- pictures: windows_pictures.c --- */

/* The picture of a file or, with `bytes`, that is these. `side` is what it should fit into, or 0 for its own size. A menu
 * and an icon both take 32 bits for a dot; `flat` has the colors multiplied by the opacity, as menus want them. */
typedef struct {
    int w, h;
    BYTE *bits; /* blue, green, red, opacity, from the top on */
} Picture;
BOOL picture_of(const WCHAR *path, const uint8_t *bytes, size_t len, int side, BOOL flat, Picture *out);
HBITMAP bitmap_of(const Picture *p);
HICON icon_of(const Picture *p);
/* The bytes of a PNG file. The caller frees them. */
BYTE *png_of(const uint8_t *bytes, size_t len, size_t *size);

/* --- WinRT: windows_notices.c --- */

typedef struct Object Object; /* any object of COM */
typedef struct {
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(Object *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(Object *);
    ULONG(STDMETHODCALLTYPE *Release)(Object *);
} ObjectVtbl;
struct Object {
    const ObjectVtbl *v;
};
#define DROP(x) do { if (x) { ((Object *)(void *)(x))->v->Release((Object *)(void *)(x)); (x) = NULL; } } while (0)
void *rt_text(const WCHAR *text); /* an HSTRING, for rt_drop */
void rt_drop(void *text);
HRESULT rt_class(const WCHAR *name, REFIID id, void **out); /* the interface of a class itself */
HRESULT rt_new(const WCHAR *name, REFIID id, void **out);
/* An object that hears an event, with the interface `id`. It calls `heard` from any thread, with what it was made with. */
Object *rt_handler(const GUID *id, void (*heard)(void *data, Object *args), void (*end)(void *data), void *data);

/* --- places on the screen: windows_window.c --- */

/* `r`, in pixels, in points of the screen. */
void to_points(const RECT *r, double out[4]);
void window_ask(uint8_t kind, const char *tag, In *in);
void window_rests(void);
void displays_changed(void);
void tell_displays(void);
void window_stop(void);

/* --- who does what --- */

BOOL start_once(uint32_t single, const uint8_t *args, size_t args_len); /* FALSE if another one runs, and has them now */
BOOL received(const COPYDATASTRUCT *data);
void links_ask(const char *tag, In *in);
void autostart_ask(const char *tag, In *in);
void forget_app(void); /* all of it in the registry */
void files_job(uint8_t kind, const char *tag, In *in, HWND owner);
void alert_job(uint8_t kind, const char *tag, In *in, HWND owner);
void alert_start(uint8_t kind, const char *tag, const In *in); /* lists it, and shows it on a thread of its own */
void alert_close(const char *tag);
void recent_job(uint8_t kind, const char *tag, In *in, HWND owner);
void clipboard_ask(uint8_t kind, const char *tag, In *in);
void notices_start(void);
void notices_ask(uint8_t kind, const char *tag, In *in);
void notices_stop(void);
void notices_forget(void);
void media_ask(const char *tag, In *in);
void media_stop(void);
void taskbar_ask(uint8_t kind, const char *tag, In *in);
void taskbar_button(void); /* the app's window has a new one */
void tray_ask(uint8_t kind, const char *tag, In *in);
void tray_message(WPARAM w, LPARAM l);
void tray_menu(UINT number);
void tray_again(void);  /* the taskbar is a new one */
void tray_retry(void);  /* or was busy */
void tray_colors(void); /* or looks different, or has another size */
void tray_settled(void);
void tray_stop(void);
void shortcuts_ask(uint8_t kind, const char *tag, In *in);
void shortcut_pressed(int number);
void shortcuts_stop(void);
/* Keys as people write them, `Ctrl+Shift+K`. The caller frees it. */
WCHAR *keys_label(uint8_t mods, const char *key);
void awake_ask(uint8_t kind, const char *tag, In *in);
void awake_stop(void);
void color_job(uint8_t kind, const char *tag, In *in, HWND owner);
#endif
