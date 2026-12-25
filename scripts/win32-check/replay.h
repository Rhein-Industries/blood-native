/* What the parts of the test program share: the page, the events that came out, and a user. */
#ifndef WIN32_CHECK_REPLAY_H
#define WIN32_CHECK_REPLAY_H

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include "win32_host.h"

/* A view as the core has it. The path is made of the keys from the page down to it. */
typedef struct { uint64_t id; double x, y, w, h; char path[160]; } Frame;
extern Frame frames[256];
extern int n_frames;

const Frame *frame_at(const char *path);
BnView *view_at(const char *path);
const char *path_of(uint64_t id);

typedef struct { uint8_t kind; uint64_t id; double time, a, b, c, d; uint32_t mods, code, len; char text[1024]; } Event;
BOOL take_event(double ms, Event *e);

/* Counts and prints. What comes after `ok` is only shown when it is not. */
void check(const char *name, BOOL ok, const char *more, ...);
void same(const char *name, const char *got, const char *want);

/* A change made here, in the bytes that the core would send. */
void change(uint8_t op, uint64_t id, const void *rest, size_t n);
void focus(const char *path);

/* What the page says until it is quiet, some words for each event of the kinds that are asked for. */
const char *said(uint32_t kinds);
extern BOOL whole_keys;        /* says also where a key is and what it types alone */
extern char said_text[8192]; /* its last answer */
/* Everything it says in a stretch of time. */
const char *said_for(double ms, uint32_t kinds);
#define ONLY(kind) (1u << (kind))
#define ANY (~(ONLY(BN_EV_FRAME) | ONLY(BN_EV_ENV) | ONLY(BN_EV_FACTS)))
#define MAIN (ANY & ~(ONLY(BN_EV_HOVER) | ONLY(BN_EV_ACTIVE) | ONLY(BN_EV_FOCUS) | ONLY(BN_EV_SELECT)))
/* What a field says besides the keys it leaves to the app. */
#define IN_FIELDS (MAIN & ~ONLY(BN_EV_KEY))

POINT on_screen(double x, double y);
void middle_of(const char *path, double *x, double *y);
void send(DWORD flags, double x, double y, DWORD data);
void hand_to(double x, double y);
void click_at(double x, double y);
void click(const char *path);
void key(WORD vk, BOOL up);
void type(WORD vk);
void with(WORD held, WORD vk);
void type_text(const WCHAR *t);
/* One finger, which only a touch screen has. phase: 0 down, 1 move, 2 up, 3 cancel */
static inline void bn_touched(int phase, float x, float y) { bn_finger(1, phase, x, y, NULL); }
/* The Unix program that presses real keys, which Wine can start; not there on Windows. */
BOOL xdotool(const WCHAR *what);

const char *field_text(const char *path);
const char *clipboard(void);
BnPixmap shot(double x, double y, double w, double h); /* after all of it is painted anew */
BnPixmap on_window(double x, double y, double w, double h);

/* replay_wire.c: a change buffer made here. begin(), what is to change, end(). */
void begin(void);
uint32_t end(void);         /* whether it was read to its end */
uint32_t apply_part(size_t len); /* only its first bytes, right before memory that cannot be read */
size_t made(void);          /* how many bytes there are so far */
uint8_t *made_bytes(void);
void restart_at(size_t len); /* forgets the bytes after these; also 0, for what is no buffer */
void put8(uint32_t x);
void put16(uint32_t x);
void put32(uint32_t x);
void put64(uint64_t x);
void putf(double x);        /* as 32 bits */
void putd(double x);
void puts_(const char *s);
size_t open_part(void);     /* a length, followed by that many bytes */
void close_part(size_t at);
void create(uint64_t id, uint64_t parent, uint64_t after, uint32_t kind, uint32_t layer);
void frame(uint64_t id, double x, double y, double w, double h);
void ground(uint64_t id, uint32_t color);
void wants(uint64_t id, uint32_t w);
void command(uint32_t code); /* starts an operation, which goes on until the next one */
void op(uint32_t code, uint64_t id); /* one that is about a view */
void style(uint32_t color, double size);
void label(uint64_t id, const char *text, const char *link); /* with a link, "Read " comes before it */
void field(uint64_t id, BOOL many, const char *text);
void control(uint64_t id, uint32_t kind, double value, const char *text);
void name(uint64_t id, const char *text);
void access_of(uint64_t id, const BnAccess *a);
void remove_all(void);

/* replay_rules.c, replay_attack.c */
void page_rules(void);
void page_attack(void);
void page_leaks(void);
extern uint32_t rounds; /* how much of it */

/* replay_window.c */
extern const char *records; /* the folder that the program was given */
void page_window(void); /* with a window manager, where there are any */
void page_hebrew(void); /* with that language */
void page_hand(void);   /* without one */
void page_start(void); /* opens a window itself */
#define OPENED "--opened"
int was_opened(const char *address); /* the program was started to open an address */

/* replay_frame.c */
void states_of_window(void);
void beside_a_field(void);
void key_that_never_came_up(void);
void places_of_a_press(void);
void shared_finger(void);
void first_orders(void);
void by_a_view(void); /* without a window manager */

/* replay_life.c */
void page_life(void); /* with a window manager */
void first_away(void); /* opens a window itself */

/* replay_parts.c */
void page_parts(void);

/* replay_hands.c */
void page_hands(void); /* with a window manager */

/* replay_pages.c */
void page_controls(void);
void page_open(void);
void page_input(void);
void page_text(void);
void page_looks(void);
void page_images(void);
void page_canvas(void);

/* replay_access.c */
void page_roles(void);
void read_controls(void);
extern int lost_elements;     /* how many a screen reader found in the wrong place */
void said_links(void);        /* the links in texts, for screen readers */
void said_drawn(void);        /* the text of an editor that draws itself, and menus for screen readers */
void said_acts(void);         /* what it offers to do, and what it says by itself */
void said_more(void);         /* what an app may say of a view beyond its name */
const char *read_names(void); /* every element with its name and states, a line for each */
void drop_element(void);      /* before the window closes */

#endif
