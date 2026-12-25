/* What the files of the Win32 host share. The window holds one tree of views that Direct2D draws;
 * only buttons, check boxes, sliders and progress bars are windows of their own. All sizes are in
 * points (1/96 inch) unless a name says pixels. */
#ifndef BLOOD_NATIVE_WIN32_HOST_H
#define BLOOD_NATIVE_WIN32_HOST_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef COBJMACROS
#define COBJMACROS
#endif

#include "native_host.h"
#include "win32_com.h"

typedef struct BnView BnView;
typedef struct BnPara BnPara;
typedef struct BnEdit BnEdit;
typedef struct BnPicture BnPicture;
typedef struct BnProvider BnProvider;
typedef struct BnCarry BnCarry;

/* A native control: its window, or for a switch and a spinner, which Windows has no window for, the
 * state they are drawn from. */
typedef struct {
    uint8_t kind;
    HWND window;
    WNDPROC base;
    double value, lo, hi;
    WCHAR *label;
    /* As of the picture being drawn, in pixels of the main window. */
    RECT at, clip;
    COLORREF behind;
    BOOL dark;             /* whether it is drawn for a dark ground */
    BOOL must_draw, covered;
    UINT32 drawn_no;       /* the picture it was last in */
    /* The window itself: where it was put, and whether a picture of it is drawn instead, because
     * something covers or changes it. */
    RECT put, put_clip;
    BOOL shown, own;
    BnBitmap *picture;
    UINT32 picture_age;
    BOOL picture_old, held;
} BnControlBox;

typedef struct { double from_x, from_y, x, y, since, ms; float from_zoom, zoom; } BnGlide;

/* What moves a scrolling view, besides a finger. After a fling it runs on until it is slow, and what is past an
 * edge comes back, each direction by itself. */
typedef struct {
    BOOL gliding, flinging, back[2];
    BnGlide glide;
    double vx, vy, last;                       /* of a fling, in points per millisecond */
    double back_from[2], back_v[2], back_since[2];
    double rests_at;                           /* when a turn of the wheel is over, 0 for none */
    uint8_t phase, told;                       /* BN_SCROLL_*, and as the app was last told */
    double told_x, told_y;                     /* how far past its edges it was told to be */
    double speed_x, speed_y;                   /* points per second */
} BnMotion;

/* A text that a view draws itself, as it is told to screen readers. Places are UTF-16 units. */
typedef struct { int from, to; BnBox box; } BnDrawnLine;
typedef struct {
    WCHAR *text;
    int len, from, to;
    BnBox caret;
    BnDrawnLine *lines;
    int n;
} BnDrawnText;

/* An own item in the menu of a text. */
typedef struct { char *name; WCHAR *label; } BnItem;

struct BnView {
    uint64_t id, born;  /* no other view was ever born with the same number */
    uint32_t kind, layer, wants, depth;
    uint8_t role;
    BOOL shares;        /* a finger on it may still press and scroll what is there */
    uint8_t ways;       /* BN_WAY_*: where a finger goes that is for the app all the same */
    uint8_t leaves;     /* BN_WAY_*: where a finger that is the view's own goes to scroll what is around it */
    uint8_t finds;      /* BN_FINDS_* */
    BnSides slop;       /* it is found so far beyond its edges */
    float long_ms;      /* holding a finger on it so long does something else than open a menu, 0 if not */
    BnView *parent, *first, *last, *prev, *next;
    BnView *hash_next;
    BnRect frame;
    BnSides pad;
    BnStick stick;      /* how it is held in sight */
    BnLook look;

    /* While something changes over time: where it started and when. */
    BOOL easing;
    BnLook from;
    BnRect from_frame;
    double since;
    float progress;

    uint8_t *content;
    size_t content_len;
    BnPara *para;       /* text */
    BnPicture *picture; /* image */
    BnEdit *edit;       /* field */
    BnControlBox *control;
    BnBitmap *drawing;  /* canvas, as last drawn */
    BnSizeU drawing_size;
    float drawing_scale;
    uint32_t drawing_ink, drawing_age;

    float extent_w, extent_h; /* scroll */
    BnScroll how;
    double at_x, at_y;
    double past_x, past_y; /* how far it is pulled past its edges, below 0 past the left and the top */
    float zoom;            /* how many times its size it shows its content */
    BnMotion move;

    BnCarry *carry;     /* what goes along when it is dragged out of the window */
    BnTyping typing;    /* what typing into it is like */
    BnItem *items;      /* in the menu of its text */
    int n_items;

    BOOL hovered, active, focused;
    BOOL hover_told;    /* what the app knows of `hovered` */
    UINT32 seen;        /* the number of the picture it was last part of, 0 for none */
    BnBox area;         /* what it and all that is in it covered in the window when it was last painted */
    BOOL stale;         /* it looks different by now, or is somewhere else */

    /* Accessibility, as in BnAccess. */
    uint8_t checked, selected, expanded, pressed, disabled, hidden, read_only, required, invalid, busy, orientation, ranged, skipped, one, live, current, popup;
    uint32_t level, position, count;
    double now, min, max;
    uint64_t described_by, controls, active_part;
    uint8_t acts; /* the actions that the app offers, of those that UI Automation has a word for */
    WCHAR *label, *hint, *value, *description, *test_id;
    BnProvider *provider, **links; /* of the view, and of the links in its text */
    int n_links;
    BnDrawnText *drawn_text;
};

typedef struct {
    uint8_t kind;
    uint64_t id;
    double a, b, c, d;
    uint32_t mods, code;
    const char *text;
    double time;   /* when it happened, 0 for now */
} BnEvent;

/* ---- win32.c: the window, the queue and the tree ---- */

typedef struct {
    HWND window;
    BnView *stage;
    UINT dpi;              /* of the screen it is on */
    float scale;           /* pixels per point */
    int width, height;     /* pixels */
    BOOL dark, contrast, still, active;
    BOOL rtl, system_rtl; /* from which side texts start: in the app's language, and in the system's */
    BOOL system_dark;      /* what the user set, where the app may want `dark` otherwise */
    uint8_t appearance;    /* what the app wants: 0 the system's, 1 light, 2 dark */
    BOOL dirty;            /* the picture is out of date */
    BnView *focus;         /* gets the keys while the window has them */
    BOOL has_keys;      /* the keyboard is with this window; `focus` stays where it is without it */
    BOOL focus_visible; /* the user goes by keyboard */
    int applying;       /* the core's changes are being carried out */
} BnHost;
extern BnHost bn_host;

void bn_push(BnEvent ev);
double bn_message_time(void); /* when the user did what is being handled; never earlier than what was told before */
BOOL bn_is_waiting(const BnView *v, uint8_t kind); /* whether the app has yet to hear of such an event */
BnView *bn_find(uint64_t id);
void bn_dirty(void);           /* everything has to be painted again */
void bn_redraw(BnView *v);     /* only this view, with all that is in it, and what it leaves uncovered */
void bn_ask_paint(void);       /* a picture, of what is damaged */
void bn_want_tick(void);
void bn_yield(void);
void bn_in_loop(BOOL on); /* Windows runs a loop inside of a message, from which the app goes on */
uint32_t bn_ink(void);     /* the color of text that has none */
uint32_t bn_ground(void);  /* the color of the window */
uint32_t bn_system_color(int which); /* COLOR_* */
BOOL bn_enabled(const BnView *v);
BnView *bn_next_in_tree(BnView *v, const BnView *root);
BOOL bn_within(const BnView *v, const BnView *root);
WCHAR *bn_wide(const char *utf8, size_t len);
char *bn_narrow(const WCHAR *text, int len);
void *bn_alloc(size_t n);
void bn_blink_after(double ms); /* below 0: no more */
void bn_fullscreen(BOOL on);
BOOL bn_is_fullscreen(void);
/* The window itself, for the package `system` too, which declares these again. A mode is 0 as usual, 1 as large as
 * the screen, 2 filling it. */
HWND bn_window(void);          /* NULL while there is none */
void bn_show_window(BOOL on);  /* to the front, as it lay, or away while the app runs on */
void bn_reopened(void);        /* the user started the app again */
int bn_lies(RECT *usual);      /* its mode, and where it is, or goes back to, as usual, in pixels of the screen */
void bn_lay(int mode, const RECT *usual); /* with NULL it keeps its place */

extern BOOL bn_focus_given; /* these changes give the focus to a view */

/* ---- win32_facts.c: what surrounds the window ---- */

enum { BN_MSG_NETWORK = WM_APP + 0x62, BN_MSG_MENU /* of the view with this number, as a screen reader asked for it */ };
void bn_facts_start(HWND w);
void bn_facts_stop(void);
void bn_facts_settings(BOOL always); /* reads what the user set again; `always`: tells the language even so */
DWORD bn_build(void); /* the number of this Windows: 19045, or 0 */
BOOL bn_facts_message(UINT msg, WPARAM w, LPARAM l); /* whether the message was one of these */
void bn_life_changed(void);          /* the window came or went */
void bn_session_ends(BOOL on);
enum { BN_HAND_KEYS, BN_HAND_POINTER, BN_HAND_TOUCH };
void bn_hand(int kind);              /* what the user does something with now */
const WCHAR *bn_settings_page(void); /* the address of what the system's settings say of apps */
/* What the core calls a connection. `cost` is 0 if unknown, 1 for none, 2 and 3 for some. */
void bn_network_words(BOOL wifi, BOOL cellular, UINT32 type, int cost, BOOL roams, BOOL constrained, char out[80]);

/* ---- win32_gfx.c: Direct2D and pictures ---- */

typedef struct BnGroup BnGroup;
typedef struct {
    BnD2dFactory *factory;
    BnDc *dc;
    BnBrush *brush;        /* one solid brush for everything */
    float scale;           /* pixels per point of the target */
    BnMatrix world;
    float opacity;         /* of what is drawn directly */
    BnBox clip;            /* in the target's points */
    BnPoint origin;        /* where the target lies in the window */
} BnGfx;
extern BnGfx bn_gfx;

#define BN_FREE(x) do { if (x) { (x)->v->Release(x); (x) = NULL; } } while (0)

BOOL bn_gfx_start(void);
void bn_gfx_stop(void);
BOOL bn_gfx_begin(HWND window, int width, int height, float scale);
/* Whether what it draws on still holds the picture before the last one, and shows the last one. */
BOOL bn_gfx_holds(void);
/* Shows only the `n` parts, in pixels, as changed; all of it with 0. FALSE if the picture was lost. */
BOOL bn_gfx_end(BOOL show, const RECT *parts, int n);
/* Forgets the device after an error, so that the next picture starts with a new one. */
void bn_gfx_lost(void);
UINT32 bn_gfx_age(void);
/* Gives back everything that can be made again, and returns how many bytes of pictures that were. */
size_t bn_gfx_trim(void);

BnMatrix bn_mul(BnMatrix first, BnMatrix then);
BOOL bn_invert(BnMatrix m, BnMatrix *out);
BnPoint bn_apply_to(BnMatrix m, float x, float y);
BnBox bn_box_of(BnMatrix m, BnBox b);
BnBox bn_overlap(BnBox a, BnBox b);
BOOL bn_empty(BnBox b);
void bn_set_world(BnMatrix m);
void bn_set_clip(BnBox b); /* in the target's points */

BnRgba bn_rgba(uint32_t color);
BnBrush *bn_solid(uint32_t color);
void bn_fill_box(BnBox b, uint32_t color);

/* A rounded box whose radii fit, `grow` larger on every side. */
typedef struct { BnBox box; float r[4], ry[4]; /* across and down, from the top left clockwise */ } BnRound;
BnRound bn_round(const float radius[4], float w, float h, float grow);
BnRound bn_round_in(BnRound r, BnSides by);
BOOL bn_is_square(const BnRound *r);
float bn_snap(float x);
BnGeometry *bn_round_shape(const BnRound *outer, const BnRound *hole);
BnGeometry *bn_path(BnSink **sink);
BnBezier bn_corner(const BnRound *r, int corner, BnPoint *from); /* clockwise */
void bn_add_round(BnSink *s, const BnRound *r);
void bn_fill_shape(BnGeometry *g, BnBrush *b);

/* Draws apart from the target until bn_group_end, which puts it there: faded, cut to a shape (which
 * it releases) and blurred. NULL when nothing of `bounds` shows or there is no room for another one,
 * and then there is nothing to end. */
BOOL bn_shows(BnBox bounds); /* whether any of it is in the part that is drawn */
BnGroup *bn_group_begin(BnBox bounds);
void bn_group_end(BnGroup *g, float opacity, BnGeometry *shape, float blur);
/* Draws onto a bitmap that starts out empty, until bn_group_leave. */
BnGroup *bn_group_on(BnBitmap *own, int w, int h);
void bn_group_leave(BnGroup *g);

/* Pixels, premultiplied BGRA. */
typedef struct { uint32_t *bits; int w, h; } BnPixmap;
BnBitmap *bn_bitmap(const BnPixmap *from, int w, int h, uint32_t options);
/* Copies the target's pixels in `part`. */
BOOL bn_read_target(RECT part, BnPixmap *out);
BOOL bn_read_bitmap(BnBitmap *from, RECT part, BnPixmap *out);
void bn_blur(BnPixmap *p, float deviation);
void bn_shadow(const BnRound *shape, const BnShadow *s, BOOL opaque);
void bn_inner_shadow(const BnRound *shape, const BnShadow *s);
BnBrush *bn_gradient(const BnGradient *g, float w, float h);
BnBrush *bn_stops_brush(int kind, const float *v, const BnStop *stops, int n);
uint32_t bn_color_at(const BnStop *s, int n, float t);

BnPicture *bn_picture(BnStr path);
void bn_picture_free(BnPicture *p);
BOOL bn_picture_size(BnStr path, int *w, int *h);
/* With a tint, its opacity in that color. The bitmap stays the picture's. */
BOOL bn_picture_good(BnPicture *p); /* it can be shown */
BnBitmap *bn_picture_bitmap(BnPicture *p, uint32_t tint, int *w, int *h);

/* ---- win32_text.c: DirectWrite ---- */

BOOL bn_text_start(void);
void bn_text_stop(void);
/* The language that the app is in, for the forms of letters: from the next `bn_text_settings` on. Empty for the user's. */
void bn_text_language(BnStr tag);
BOOL bn_text_settings(BOOL installed); /* whether the system's font is another now; `installed`: look for new ones */
BnPara *bn_para(BnIn *in);
void bn_para_free(BnPara *p);
void bn_para_measure(BnPara *p, float width, double *w, double *h, double *baseline);
void bn_para_draw(BnPara *p, float x, float y, float width, uint32_t ink);
const WCHAR *bn_para_text(const BnPara *p);
BOOL bn_para_selectable(const BnPara *p);
UINT32 bn_para_at(BnPara *p, float x, float y); /* the position nearest to a point */
void bn_para_select(BnPara *p, UINT32 from, UINT32 to);
BOOL bn_para_selection(const BnPara *p, UINT32 *from, UINT32 *to);
void bn_para_word(const BnPara *p, UINT32 at, UINT32 *from, UINT32 *to);
const char *bn_para_link(BnPara *p, float x, float y); /* the address of the link at a point, or NULL */
BOOL bn_para_has_link(const BnPara *p, const char *address);
/* How many links a text has, and where the one with the number `n` is, from 1 on. */
int bn_para_links(const BnPara *p, int n, UINT32 *from, UINT32 *to);
int bn_para_link_under(BnPara *p, float x, float y); /* the number of the link at a point, or 0 */
const char *bn_para_address(const BnPara *p, int n);
BnBox bn_para_box(BnPara *p, float width, UINT32 from, UINT32 to); /* what a part of the text takes */
/* The font a style asks for: its family on this computer, size, weight, and what one line of it needs. */
typedef struct {
    WCHAR family[LF_FACESIZE];
    uint8_t others[3]; /* families for letters that it does not have, by numbers of win32_text.c, or 0 */
    float size, ascent, descent, line;
    uint16_t weight;
    BOOL italic;
} BnFontInfo;
BnFontInfo bn_font_info(const BnTextStyle *t);
BOOL bn_runs_left(const WCHAR *s, int n); /* the text is read from right to left */
/* A single run of text on its baseline, for drawings and hints. */
typedef struct { float w, h, baseline; } BnExtent;
BnLayout *bn_line_layout(const BnTextStyle *t, const WCHAR *text, int len, float width, BnExtent *size);
void bn_line_draw(BnLayout *l, float x, float y, BnBrush *ink);
BnGeometry *bn_line_outline(BnLayout *l, float x, float y);

/* ---- win32_canvas.c ---- */

void bn_canvas_draw(BnView *v, BnBox inside);
extern BOOL bn_canvas_exact; /* for tests: never leave the mixing of colors to Direct2D */

/* ---- win32_view.c: looks, easing, places ---- */

BnView *bn_view_make(uint64_t id, uint32_t kind, uint8_t role);
void bn_view_free(BnView *v);
void bn_view_set_look(BnView *v, BnLook look);
void bn_view_set_frame(BnView *v, BnRect frame, BnSides pad, BnStick stick);
void bn_tell_loaded(const BnView *v); /* of its picture, or that there is none to be shown */
void bn_view_set_content(BnView *v, const uint8_t *bytes, size_t len);
BOOL bn_view_holds(const BnView *v, BnPoint p); /* whether a point in the view is on it, or close enough */
extern int bn_reopeners; /* how many views have BN_FINDS_ALL */
BnRect bn_view_frame(const BnView *v);   /* at this moment */
BnMatrix bn_view_world(const BnView *v); /* from the view to the window, at this moment */
BnBox bn_view_inside(const BnView *v);   /* where its content goes, in the view */
BOOL bn_view_step(BnView *v, double now); /* returns whether there is more to come */
BOOL bn_paint(void); /* FALSE if there is no picture */
void bn_damage(BnBox part); /* of the window; bn_ask_paint asks for the picture */
void bn_damage_all(void);
extern int bn_told_parts; /* for tests: how many parts of it Windows was told of as changed, 0 for all of it */
extern float bn_painted; /* for tests: how much of the window the last picture was made anew, from 0 to 1 */
BOOL bn_in_sight(const BnView *v);
/* What is under a point: past what is disabled, or if that is so, with it. */
BnView *bn_pick(float x, float y, BOOL disabled);
BOOL bn_to_view(const BnView *v, float x, float y, BnPoint *out);
UINT32 bn_picture_no(void);
float bn_on_pixel(double at);

/* ---- win32_scroll.c ---- */

void bn_scroll_set(BnView *v, BnIn *in);
void bn_scroll_to(BnView *v, double x, double y, double ms);
void bn_scroll_room(const BnView *v, double *x, double *y); /* how far it scrolls */
double bn_scroll_goal(const BnView *v, BOOL across); /* where it is on the way to */
BOOL bn_scroll_way(const BnView *v, double dx, double dy); /* whether the user can scroll it farther there */
BOOL bn_scroll_gives(const BnView *v, double dx, double dy); /* or at least pull it past its edge */
BOOL bn_scroll_moves(const BnView *v); /* something is to be done for it with time */
BOOL bn_scroll_step(BnView *v, double now);
void bn_scroll_settle(BnView *v); /* after the size of the view or its content changed */
/* A finger moves the content by so much. Then it lets go, with a speed in points per millisecond. */
void bn_scroll_pull(BnView *v, double dx, double dy, double vx, double vy);
void bn_scroll_let_go(BnView *v, double vx, double vy);
BOOL bn_scroll_catch(BnView *v); /* stops it where it is; whether it ran */
/* A wheel or a touchpad turns it to a place, over `ms`; and somebody moves it by its bar, or no longer. */
void bn_scroll_wheel(BnView *v, double x, double y, double ms);
void bn_scroll_hold(BnView *v, BOOL on);
BOOL bn_zooms(const BnView *v); /* the user may zoom it */
/* Shows its content `zoom` times its size, with a point of the content at a place in the view. */
void bn_zoom(BnView *v, double zoom, BnPoint of, BnPoint at);
void bn_zoom_to(BnView *v, float zoom, double x, double y, double ms); /* and then scrolled to there */
BnPoint bn_content_at(const BnView *v, BnPoint at); /* the point of the content at a place in the view */
BnPoint bn_held_by(const BnView *v, BnRect f); /* how far a view is moved to stay in sight */
void bn_reveal(BnView *v);
void bn_reveal_part(BnView *v, BnBox part); /* of the view */
BnBox bn_bar(const BnView *v, BOOL across, BnBox *track); /* the thumb of a scroll bar */

/* ---- win32_input.c ---- */

uint32_t bn_mods(void);
void bn_set_wants(BnView *v, uint32_t wants);
void bn_set_hovered(BnView *v, BOOL on);
typedef struct { uint8_t points; float pressure, right, down; } BnHow; /* BN_POINTS_*, how hard, and how it leans */
void bn_mouse_move(float x, float y);
void bn_mouse_leave(void);
void bn_pen_over(float x, float y, const BnHow *how); /* a pen that does not touch */
void bn_mouse_down(int button, float x, float y); /* 0 left, 1 middle, 2 right, 3 back, 4 forward */
void bn_mouse_up(int button, float x, float y);
void bn_mouse_lost(void);
void bn_mouse_given(uint64_t to); /* what is held with the main button belongs to this view alone */
/* For the fingers, which press as the mouse does. */
BOOL bn_can_press(const BnView *v);
const char *bn_link_at(const BnView *v, BnPoint p);
BnPoint bn_local(const BnView *v, float x, float y);
void bn_set_active(BnView *v, BOOL on);
void bn_press_at(BnView *v, float x, float y, int clicks, int finger); /* 0: the mouse */
int bn_count_clicks(float x, float y, int button);
void bn_leave_field(const BnView *hit);
void bn_select_none(void);
void bn_selection_ends(const BnView *hit); /* the user pressed there, which ends it unless that is a control */
BOOL bn_open_menu(BnView *hit, float x, float y); /* the innermost one around what was hit */
BnView *bn_bar_at(BnView *v, float x, float y, BOOL *across);
BnView *bn_hears_pointer(BnView *hit); /* the innermost view around it that is told of this press */
void bn_push_pointer(BnView *v, uint32_t code, float x, float y, int clicks, int finger, const BnHow *how);
BOOL bn_dismiss(BnView *hit); /* closes overlays above what was pressed; whether there were any */
/* In notches, to the right and down. */
void bn_wheel(float x, float y, double dx, double dy, BOOL precise, BOOL ctrl);
void bn_recheck_pointer(void);
void bn_check_focus(void); /* after changes: the focus cannot stay on what is hidden by now */
BOOL bn_press(BnView *v); /* as by a key or a screen reader; whether it can be pressed */
BOOL bn_press_link(BnView *v, const char *address);
/* The link that Tab went to, if any: its text and, from 1 on, its number. Then no view has the focus. */
BnView *bn_link_focus(int *n);
BOOL bn_focus_link(BnView *v, int n);
/* The core moves the focus on Tab and knows of no links, so the host goes to those on the way. It has
 * to know when the app has the key, when it answers with changes, and when it has no more to say. */
enum { BN_TAB_TAKEN, BN_TAB_ANSWERED, BN_TAB_OVER };
void bn_tab(int phase, const char *key, uint32_t mods);
BnView *bn_modal(void); /* the topmost overlay that lets nobody past, or NULL */
BOOL bn_is_reached(const BnView *v); /* no such overlay is in front of it */
BOOL bn_set_cursor(void);
BOOL bn_bar_busy(const BnView *v, BOOL across); /* the pointer is at it */
/* A bit of a key message that Windows leaves free: this one was handled before, and is for the control alone. */
#define BN_KEY_PASSED 0x02000000
BOOL bn_key(UINT msg, WPARAM key, LPARAM info); /* whether the key was used */
void bn_type_key(const char *name, uint32_t mods); /* for tests: goes down and up */
void bn_take_keys(BnIn *in);  /* those that the app gets first */
void bn_pass_key(BOOL on);    /* its answer to the first one that waits */
void bn_input_stop(void);     /* the window closes */
void bn_keys_lost(void);      /* the keys that are down will come up elsewhere */
BOOL bn_command_key(UINT command, BOOL by_key); /* a button for going back and such, that is no key */
void bn_context_of(BnView *v); /* opens the menu for it, as the menu key does */
void bn_selected_do(int what); /* BN_EDIT_* with the text that is selected outside of fields */
void bn_step(BnView *v, BOOL up); /* a screen reader wants more or less */
enum { BN_BY_POINTER, BN_BY_KEY, BN_BY_APP };
void bn_focus(BnView *v, int by);
BOOL bn_can_focus(const BnView *v);
void bn_window_focus(BOOL on);
void bn_focus_moved(void); /* tells the app of it, once it may */
void bn_by_pointer(void);  /* the user went on with the mouse */
void bn_forget(BnView *v);
BnView *bn_goes_on(const BnView *v); /* where the core goes on with a finger or a button, if the view goes away under it */
BOOL bn_copy(const WCHAR *text, int len);

/* ---- win32_touch.c ---- */

/* phase: 0 down, 1 move, 2 up, 3 cancel. `pointer` is the number that Windows has for the finger or the pen. */
void bn_finger(uint32_t pointer, int phase, float x, float y, const BnHow *how);
BOOL bn_touch_step(double now);
void bn_finger_given(uint32_t finger, uint64_t to); /* it belongs to this view alone, or with 0 it may scroll */
void bn_touch_forget(BnView *v);
BOOL bn_is_finger(uint32_t pointer); /* it is down */
/* What a message of Windows says of a finger or a pen: POINTER_FLAG_* and POINTER_CHANGE_*, and a place in points. */
typedef struct { uint32_t id; UINT msg; uint32_t flags; int change; BOOL pen, barrel; float x, y; BnHow how; } BnContact;
BOOL bn_contact(const BnContact *c); /* whether it was used */
BOOL bn_pointer_message(HWND w, UINT msg, WPARAM wp, LPARAM lp); /* the same for a message */
void bn_touch_stop(void); /* the window closes */

/* ---- win32_type.c ---- */

void bn_type_into(BnView *v); /* the view that has the keys by now, or NULL */
void bn_type_end(void);       /* what is composed is written down where it was begun */
BOOL bn_is_typing(void);      /* what the keyboard writes comes as text */
void bn_type_at(BnView *v, BnRect caret);
/* Whether they were used. */
BOOL bn_type_char(WCHAR c);
BOOL bn_type_ime(UINT msg, WPARAM w, LPARAM l, LRESULT *out);
void bn_type_goal(uint64_t id);  /* the field that gets what is typed while none has the focus, or 0 */
void bn_type_goal_now(BOOL composes); /* the focus went, or an input method begins to compose */
void bn_type_text(BnView *v, const WCHAR *text); /* as if it was typed */
WCHAR *bn_clipboard(void);
void bn_paste(BnView *v);

/* ---- win32_goods.c: what is dropped and pasted ---- */

struct IDataObject;
enum { BN_LOOK, BN_READ }; /* only what is there, as far as it can be told at once, or all of it */
char *bn_goods(struct IDataObject *from, int how, double most); /* as in BN_EV_DROP; the caller frees it */
BOOL bn_has_goods(struct IDataObject *from, BOOL *text);
char *bn_pasted(double most);     /* what the clipboard holds, in the same form */
BOOL bn_pasteable(void);          /* it holds something else than text */
void bn_goods_stop(void);         /* deletes the files that were made for the app */

/* ---- win32_field.c ---- */

void bn_set_breaks(WCHAR *t, WCHAR end); /* one character for every kind of line end */

void bn_edit_set(BnView *v, BnIn *in);
void bn_edit_again(BnView *v, BnIn *in); /* its looks anew, with the text that it has */
void bn_edit_measure(BnIn *in, double width, double *w, double *h, double *baseline);
void bn_edit_free(BnEdit *e);
void bn_edit_draw(BnView *v, BnBox inside);
void bn_edit_focus(BnView *v, BOOL on); /* with NULL, no field has the keys */
void bn_edit_select_all(BnView *v);
BOOL bn_edit_key(BnView *v, UINT vk, uint32_t mods, BOOL repeat); /* whether the field used it */
void bn_edit_char(BnView *v, WCHAR c);
void bn_edit_typed(BnView *v, UINT vk, LPARAM info); /* a key went down whose characters follow */
void bn_edit_type(BnView *v, const WCHAR *text);   /* in place of what is selected */
void bn_edit_insert(BnView *v, const WCHAR *text); /* at the cursor */
void bn_edit_compose(BnView *v, BOOL on);          /* for tests: an input method begins or ends */
BOOL bn_edit_ime(BnView *v, UINT msg, WPARAM w, LPARAM l, LRESULT *out);
void bn_edit_mouse(BnView *v, int phase, float x, float y, int clicks);
BOOL bn_edit_wheel(BnView *v, double dy, UINT lines);
void bn_edit_select(BnView *v, size_t from, size_t to); /* bytes of UTF-8 */
char *bn_edit_text(BnView *v, size_t *cursor);          /* cursor: in characters */
/* For screen readers. A place is a number of UTF-16 units. A password reads as dots. */
WCHAR *bn_edit_plain(BnView *v, int *len);
void bn_edit_selection(BnView *v, int *from, int *to);
void bn_edit_set_selection(BnView *v, int from, int to);
BOOL bn_edit_line(BnView *v, int at, int *from, int *to); /* the line on the screen, with its break */
BOOL bn_edit_spot(BnView *v, int at, BnBox *out);         /* the left edge of a letter, in the view */
int bn_edit_near(BnView *v, float x, float y);
void bn_edit_show(BnView *v, int at);
BOOL bn_edit_search(const BnView *v);
BOOL bn_edit_password(const BnView *v);
BOOL bn_edit_readonly(const BnView *v);
BOOL bn_edit_selects(BnView *v); /* something in it is selected */
const WCHAR *bn_edit_hint(const BnView *v);
BOOL bn_edit_blink(BnView *v); /* whether its cursor blinks */
void bn_edit_menu(BnView *v, float x, float y);
void bn_edit_typing(BnView *v);       /* what is said of typing into it has changed */
void bn_edit_do(BnView *v, int what); /* BN_EDIT_* */
void bn_edit_end_composing(BnView *v);
BOOL bn_edit_composing(const BnView *v);
/* A menu with the view's own items below `own`. Returns what was chosen; an own item has told of it. */
UINT bn_text_menu(BnView *v, HMENU m, float x, float y, char *(*selected)(BnView *v));

/* ---- win32_control.c ---- */

BOOL bn_control_start(void);
/* What is made between the two has the looks of today's Windows, on any thread. */
ULONG_PTR bn_styles_on(void);
void bn_styles_off(ULONG_PTR cookie);
void bn_control_set(BnView *v, BnIn *in);
void bn_control_free(BnControlBox *c);
void bn_control_measure(BnControl c, double *w, double *h, double *baseline);
void bn_control_draw(BnView *v, BnBox inside);
/* While a picture is drawn: something is drawn over what is there already, and whether it is drawn
 * apart from the window (more than one at a time). */
void bn_controls_begin(void);
void bn_control_cover(BnBox area);
void bn_control_apart(int by);
BOOL bn_controls_settle(void); /* whether the picture has to be drawn again */
/* Moves the windows to where the views were painted. */
void bn_controls_place(void);
void bn_controls_settings(void);
BOOL bn_control_message(UINT msg, WPARAM w, LPARAM l, LRESULT *out);
void bn_control_focus(BnView *v, BOOL on);
BOOL bn_control_takes_keys(const BnView *v);
void bn_control_enable(BnView *v);
/* phase: 0 down, 1 move, 2 up; for a control that is no window or not shown as one */
void bn_control_mouse(BnView *v, int phase, float x, float y);
/* Whether the control has a use for a key (buttons and check boxes have it done by now). */
BOOL bn_control_key(BnView *v, UINT vk, uint32_t mods, BOOL down, BOOL repeat);
BOOL bn_control_press(BnView *v);
BOOL bn_control_slide(BnView *v, double value);
BOOL bn_control_moves(const BnView *v); /* it needs every frame */

/* ---- win32_drop.c ---- */

void bn_drop_start(HWND window);
void bn_drop_stop(HWND window);
void bn_drop_forget(BnView *v);
void bn_drop_answer(BOOL yes); /* whether what is dragged may be let go where it is */
void bn_carry(BnView *v, BnIn *in);
void bn_carry_free(BnCarry *c);
void bn_carry_begin(BnView *v); /* the user drags it out of its place */

/* ---- win32_access.c ---- */

LRESULT bn_access_object(HWND window, WPARAM w, LPARAM l);
void bn_access_set(BnView *v, BnAccess a);
void bn_access_changed(void); /* something may read differently now */
void bn_access_tell(void);    /* tells whoever listens what does */
void bn_access_focus(void); /* the keys go elsewhere */
void bn_access_gone(BnView *v);
void bn_access_stop(void);
BOOL bn_access_can_announce(void);
void bn_access_announce(BnStr text, BOOL at_once);
void bn_access_go_on_from(BnView *v); /* a screen reader reads on from there; the keys stay where they are */

#endif
