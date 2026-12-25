// Ported in part from nsh crates/nsh-platform-linux/src/native.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Views of the platform that an app or a library makes itself, for `native.element("acme/map")`. This is for both sides:
 * whoever makes such a view, and the hosts that show it. It is the same for all hosts in C, C++ and Objective-C.
 *
 * A library has a C file with a class of its own and a function that adds it, and calls that before the app runs:
 *
 *     static void *make(BnElement *e) { (void)e; return gtk_label_new(""); }
 *     static void set(BnElement *e, const char *name, BnValue v) {
 *         if (!strcmp(name, "text")) { char *s = bn_element_string(v); gtk_label_set_text(bn_element_view(e), s); free(s); }
 *     }
 *     static const BnElementClass badge = {.name = "acme/badge", .make = make, .set = set};
 *     void acme_add_badge(void) { bn_add_element(&badge); }
 *
 * Everything here happens on the main thread. What another thread finds out goes there first, by g_idle_add,
 * dispatch_async or PostMessage. */
#ifndef BLOOD_NATIVE_ELEMENT_H
#define BLOOD_NATIVE_ELEMENT_H

#include "bn_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BnElement BnElement;

/* Where a view is, in points of the window, and what of that can be seen: nothing if both sides of it are 0. */
typedef struct { double x, y, w, h, seen_x, seen_y, seen_w, seen_h, scale; } BnPlace;

/* What makes the views of one name. Only `name` and `make` are needed. */
typedef struct {
    const char *name; /* `acme/map`; what begins with `bn/` is for this library */
    /* Makes the platform's view: a GtkWidget as gtk_..._new returns it, an NSView or UIView with a reference that the
     * host then owns, or a child window of bn_element_parent as an HWND. NULL shows an empty box. */
    void *(*make)(BnElement *e);
    /* An attribute is another one than before, in no order among several. With BN_VALUE_NONE it is not set any more, and
     * the view is as if it never was. What `v` points to is gone after the call. */
    void (*set)(BnElement *e, const char *name, BnValue v);
    /* The app wants something done now. `args` are fields: see bn_named. */
    void (*command)(BnElement *e, const char *name, BnValue args);
    /* It is somewhere else, has another size, or is seen or not. The host has moved the view already: this is for
     * what has to follow by itself, and for a video that rests while nobody sees it. */
    void (*placed)(BnElement *e, const BnPlace *at);
    /* The keyboard comes: `how` is BN_FOCUS_FORWARD or BN_FOCUS_BACK for Tab, for its first or its last part, or BN_FOCUS_HERE.
     * Returns 0 if it has nothing for that; the host then gives the focus to the view itself. */
    int (*focus)(BnElement *e, int how);
    /* The node is gone. The host drops its reference of the view after this, and `e` is gone then. */
    void (*end)(BnElement *e);
} BnElementClass;
enum { BN_FOCUS_HERE, BN_FOCUS_FORWARD, BN_FOCUS_BACK };

/* Adds a class, which has to stay as it is from now on. One of the same name takes the place of the other for views
 * that are made later. */
void bn_add_element(const BnElementClass *c);

/* What `make` returned. */
void *bn_element_view(const BnElement *e);
/* The view that it goes into: for a window of Windows, which cannot be without one. */
void *bn_element_parent(const BnElement *e);
/* A pointer for the class's own use. */
void bn_element_keep(BnElement *e, void *own);
void *bn_element_kept(const BnElement *e);

/* Tells the app something, which `View.told_by` gets, and frees `t`. */
void bn_element_tell(BnElement *e, BnTell t);
/* How large the view is by itself, in points, for where the app's style leaves that open. */
void bn_element_size(BnElement *e, double w, double h);
/* Tab came to its end, or with Shift to its start: the focus goes on to what is behind or before the element. */
void bn_element_leave(BnElement *e, int back);
/* A copy with a 0 at its end, to be freed: "" if `v` is no text. */
char *bn_element_string(BnValue v);

/* ---- for hosts ---- */

/* How the element's news get to the app: an event of `kind` for the node `id`. A host sets it before its first change buffer. */
typedef void (*BnElementPush)(uint64_t id, uint32_t kind, double a, double b, const char *text);
void bn_element_host(BnElementPush push);

/* Makes the element whose name is the content of the node `id`. If nobody added a class of that name, it says so once
 * on stderr and returns NULL: the node is an empty box then, and all of these do nothing for NULL.
 *
 * What it tells while a function here runs, the app hears as well: a view that is as large as its text says so
 * in `set`. A host puts a view inside the padding of the node, cut to its corners, over its background. */
BnElement *bn_element_make(uint64_t id, BnStr name, void *parent);
/* What is left of BN_OP_ATTRS, BN_OP_TELL and BN_OP_FOCUS_INTO behind the id. The last also returns 0 if the view has to get the focus from the host. */
void bn_element_attrs(BnElement *e, BnIn *in);
void bn_element_command(BnElement *e, BnIn *in);
int bn_element_focus(BnElement *e, int how);
/* Tells the class where its view is, if that is another place than before: once it is made, and whenever it moves. */
void bn_element_place(BnElement *e, const BnPlace *at);
/* Once for each. The host drops its view after it: get that with bn_element_view first. */
void bn_element_end(BnElement *e);

/* What else a host does: a press on the view is the view's own, and sends no BN_EV_PRESS. But it is one outside of open
 * overlays, which get their BN_EV_DISMISS. BN_EV_FOCUS comes for the node when the focus comes to anything in the view, and
 * when it leaves all of it. BN_OP_FOCUS for the node, without BN_OP_FOCUS_INTO behind it, is BN_FOCUS_HERE. */

#ifdef __cplusplus
}
#endif
#endif
