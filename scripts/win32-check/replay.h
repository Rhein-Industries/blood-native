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

/* Counts and prints. What comes after `ok` is only shown when it is not. */
void check(const char *name, BOOL ok, const char *more, ...);
void same(const char *name, const char *got, const char *want);

/* A change made here, in the bytes that the core would send. */
void change(uint8_t op, uint64_t id, const void *rest, size_t n);
void focus(const char *path);

/* What the page says until it is quiet, some words for each event of the kinds that are asked for. */
const char *said(uint32_t kinds);
extern char said_text[8192]; /* its last answer */
/* Everything it says in a stretch of time. */
const char *said_for(double ms, uint32_t kinds);
#define ONLY(kind) (1u << (kind))
#define ANY (~(ONLY(BN_EV_FRAME) | ONLY(BN_EV_ENV)))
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
/* The Unix program that presses real keys, which Wine can start; not there on Windows. */
BOOL xdotool(const WCHAR *what);

const char *field_text(const char *path);
const char *clipboard(void);
BnPixmap shot(double x, double y, double w, double h);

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

#endif
