/* Shared by the files of the Linux implementation of system_host.h. */
#ifndef BN_SYSTEM_LINUX_H
#define BN_SYSTEM_LINUX_H
#include "system_host.h"
#include <gtk/gtk.h>

/* Reads a request. What is missing reads as nothing. */
typedef struct {
    const uint8_t *at, *end;
} In;
uint8_t in_u8(In *in);
uint32_t in_u32(In *in);
double in_f64(In *in);
/* The caller frees them. */
char *in_text(In *in);
char **in_texts(In *in);
GBytes *in_bytes(In *in);

/* Writes an event. `tell` sends it and frees it. */
typedef GByteArray Out;
Out *event(uint8_t kind, const char *tag);
void out_u8(Out *o, uint8_t x);
void out_u32(Out *o, uint32_t x);
void out_f64(Out *o, double x);
void out_bytes(Out *o, const void *bytes, size_t len);
void out_text(Out *o, const char *text);
void tell(Out *o);

void done(const char *tag);
/* `reason` is a BN_NO_*. */
G_GNUC_PRINTF(3, 4) void failed(const char *tag, uint8_t reason, const char *format, ...);
/* The BN_NO_* that `error` stands for. */
uint8_t why_error(const GError *error);
/* Fails with the message of `error`, which it frees, without the parts for programs. */
void failed_with(const char *tag, GError *error);

/* The app's id and name. */
extern char *app_id, *app_name;
/* The app's window, or NULL while there is none. */
GtkWindow *app_window(void);
/* Brings the window to the front. */
void present(void);
/* The window's X11 surface, or NULL on Wayland or without a window. */
GdkSurface *x11_surface(void);
/* How many pixels of X11 a point has, or 0 on Wayland. */
double x11_scale(void);
/* Keeps the token that came with a press outside the window. On Wayland it allows the next `present`. */
void keep_token(const char *token);
/* Lets the desktop work until `is_busy` says no, for a second at most. For the end of the app. */
void wait_while(gboolean (*is_busy)(void));

/* The buses, connected to when first asked for and kept. NULL with why in `error`. */
GDBusConnection *session_bus(GError **error);
/* Whether the call failed because there is nobody to answer it, not because the answer was no. */
gboolean is_absent(const GError *error);

/* The object path of a portal's request that `token` names, on this connection. */
char *portal_request(GDBusConnection *bus, const char *token);
char *portal_token(void);
#define PORTAL "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"

/* Keys as people write them, `Ctrl+Shift+K`, and the name of a key as GDK and the shortcuts
 * specification know it. The caller frees them. */
char *keys_label(uint8_t mods, const char *key);
/* A label for a button or a menu, where one `_` would mark the letter that chooses it. */
char *plain_label(const char *text);
const char *key_name(const char *key);

/* The portal's answer to a request: 0 for yes, 1 if the person said no, else 2, and `results`, an a{sv}. If
 * the call itself failed there is `error`, for `then` to free. */
typedef void (*PortalAnswer)(uint32_t code, GVariant *results, GError *error, gpointer data);
/* Calls a method of the portal that answers through a request. `args` starts the arguments, and the
 * options come last. Takes `args`, if they are floating, and `data`. */
void portal_call(GDBusConnection *bus, const char *interface, const char *method, GVariant *args, PortalAnswer then, gpointer data);

void window_ask(uint8_t kind, const char *tag, In *in);
void window_stop(void);
void media_ask(const char *tag, In *in);
void media_stop(void);
void color_ask(const char *tag);
void files_ask(uint8_t kind, const char *tag, In *in);
void pictures_ask(const char *tag, In *in);
void alert_ask(const char *tag, In *in);
void alert_close(const char *tag);
void recent_ask(const char *tag, In *in);
void clipboard_ask(uint8_t kind, const char *tag, In *in);
void clipboard_stop(void);
void notices_ask(uint8_t kind, const char *tag, In *in);
void notices_stop(void);
void launcher_ask(uint8_t kind, const char *tag, In *in);
/* Does what a menu item with this role does. FALSE if Linux has no such command. */
gboolean carry_out_role(const char *role);
void menus_ask(uint8_t kind, const char *tag, In *in);
void menus_settled(void);
void menus_stop(void);
void shortcuts_ask(uint8_t kind, const char *tag, In *in);
void shortcuts_stop(void);
void awake_ask(uint8_t kind, const char *tag, In *in);
void awake_stop(void);
#endif
