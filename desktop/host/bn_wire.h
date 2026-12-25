/* Decodes the change buffer that native/wire.blood writes. Hosts in C, C++ and Objective-C share
 * this file. All numbers are little-endian; text is UTF-8 and not NUL-terminated. A read past the
 * end gives zeros and sets `bad`, after which the host stops applying the buffer. */
#ifndef BLOOD_NATIVE_WIRE_H
#define BLOOD_NATIVE_WIRE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Goes up only when something gets another meaning. What is new comes in operations of its own and
 * at the end of others, and every operation says how long it is: read them with bn_next_op. */
#define BN_WIRE_VERSION 4

typedef struct { const uint8_t *p, *end; int bad; } BnIn;
typedef struct { const char *p; uint32_t len; } BnStr;

enum { BN_KIND_VIEW, BN_KIND_TEXT, BN_KIND_IMAGE, BN_KIND_SCROLL, BN_KIND_INPUT, BN_KIND_CANVAS, BN_KIND_CONTROL,
    BN_KIND_NATIVE /* a view that the app or a library makes: see bn_element.h. Its content is its name, a text */ };
enum { BN_BUTTON, BN_CHECKBOX, BN_SWITCH, BN_SLIDER, BN_PROGRESS, BN_SPINNER };
/* Changes to nodes, then commands. */
enum {
    BN_OP_END, BN_OP_CREATE, BN_OP_REMOVE, BN_OP_MOVE, BN_OP_FRAME, BN_OP_LOOK, BN_OP_CONTENT,
    BN_OP_WANTS, BN_OP_ACCESS, BN_OP_EXTENT,
    BN_OP_TOUCH,        /* u64 node, then bn_touch */
    BN_OP_TYPING,       /* u64 node, then bn_typing */
    BN_OP_MENU,         /* u64 node, u16 count, then bn_action for each: own items in the menu of its selected text */
    BN_OP_CARRY,        /* u64 node, u16 how many files, their paths, a text: what goes along when it is dragged. Nothing
                         * at all takes that back */
    BN_OP_ATTRS,        /* u64 node of BN_KIND_NATIVE, u16 count, then for each its name and bn_value: only what is another now */
    BN_OP_ANIMATE,      /* u64 node, then bn_track: something of it moves over time. Only for hosts that say `can motion` */
    BN_OP_DRIVE,        /* u64 node, then bn_track: something of it follows how far a view is scrolled. For the same */
    BN_OP_FOCUS = 20, BN_OP_BLUR, BN_OP_REVEAL, BN_OP_SCROLL_TO, BN_OP_SELECT, BN_OP_TITLE,
    BN_OP_COPY,         /* the text, and if there is more in the operation, the same as HTML */
    BN_OP_OPEN_URL, BN_OP_RESIZE, BN_OP_MINIMIZE, BN_OP_MAXIMIZE, BN_OP_FULLSCREEN,
    BN_OP_PASTE, BN_OP_TYPE_AT,
    BN_OP_SHOW,         /* u8: show the window, or put it away while the app runs on */
    BN_OP_ANSWER,       /* u8 BN_WAIT or BN_STAY: to a question by BN_EV_CLOSE with a code */
    BN_OP_BACK,         /* u8: somebody wants the system's back, or it does what the system does */
    BN_OP_APPEARANCE,   /* u8: 0 the system's, 1 light, 2 dark, for all that the platform draws */
    BN_OP_ANNOUNCE,     /* u8: at once, then the text a screen reader says */
    BN_OP_READER_FOCUS, /* u64: the node a screen reader goes on from */
    BN_OP_HAPTIC,       /* u8 BN_TAP_* */
    BN_OP_STATUS_BAR,   /* u8: texts as the app's look asks, 1 light, 2 dark; u8 hidden; u8 animated */
    BN_OP_ORIENTATIONS, /* u32 BN_PORTRAIT and so on, 0 for all that the app allows */
    BN_OP_APP_SETTINGS, /* opens the page for this app in the system's settings */
    /* The last selection, which X11 and Wayland keep beside the clipboard: only sent to BN_OS_LINUX. */
    BN_OP_COPY_SELECTED,  /* the text */
    BN_OP_PASTE_SELECTED, /* u64 the node that gets it as BN_EV_PASTE */
    BN_OP_RESTORE,        /* neither minimized nor maximized nor full screen */
    BN_OP_FINGER,       /* u32 finger, u64 node: it belongs to the node, or with 0 the host may scroll with it */
    BN_OP_TAKE_DROP,    /* u8: what is dragged over the window may be let go where it is */
    BN_OP_INSERT,       /* u64 node, text: typed where its caret stands, over what is selected, one step to undo */
    BN_OP_END_COMPOSING, /* u64 node: its input method finishes what it composes */
    BN_OP_EDIT,         /* u8 BN_EDIT_*, u64 node, or 0 for the text that is selected */
    BN_OP_TAKE_KEYS,    /* u16 count, then for each u32 modifiers, text: keys that the app gets first; "*" is all */
    BN_OP_TYPE_INTO,    /* u64: the field that gets what is typed while none has the focus, or 0 */
    BN_OP_ZOOM_TO,      /* u64 node, f32 zoom, f32 x, f32 y: where it is scrolled to then, u8 smooth */
    BN_OP_PASS_KEY,     /* u8: the first key that still waits (c: 4 in BN_EV_KEY) goes on to its field, or the app used it */
    BN_OP_WINDOW,         /* u8 BN_WINDOW_*, f32 the least width and height, 0 for none */
    BN_OP_FONT,           /* the path of a file with a font that texts may have from now on */
    BN_OP_LANGUAGE,       /* u8: written from right to left, and the language that the app is in: de, zh-Hant. Empty: the system's */
    BN_OP_TELL = 59,      /* u64 node of BN_KIND_NATIVE, the name of a command, then bn_fields: it does that now */
    BN_OP_FOCUS_INTO,     /* u64 node of BN_KIND_NATIVE, u8: Tab came, or came back, right after BN_OP_FOCUS for the same node */
    BN_OP_KEEP_PICTURE,   /* a name, then bn_picture: a picture to have for nodes and drawings with the address kept:NAME */
    BN_OP_DROP_PICTURE,   /* its name: nothing shows it any more */
    BN_OP_KEEP_FONT,      /* bn_kept_font: one more font that texts may have, answered by BN_EV_FONT */
    BN_OP_SNAPSHOT        /* u64 node, f32 pixels to a point or 0 for the screen's: answered by BN_EV_SNAPSHOT */
};
enum { BN_WINDOW_FRAMED = 1, BN_WINDOW_TRANSPARENT = 2, BN_WINDOW_RESIZABLE = 4 };
enum { BN_WAIT, BN_STAY };
enum { BN_EDIT_UNDO, BN_EDIT_REDO, BN_EDIT_CUT, BN_EDIT_COPY, BN_EDIT_PASTE, BN_EDIT_SELECT_ALL };
enum {
    BN_TAP_SELECTION, BN_TAP_LIGHT, BN_TAP_MEDIUM, BN_TAP_HEAVY, BN_TAP_SOFT, BN_TAP_RIGID,
    BN_TAP_SUCCESS, BN_TAP_WARNING, BN_TAP_ERROR
};
/* The device's top is up, down, on the left, on the right. */
enum { BN_PORTRAIT = 1, BN_PORTRAIT_UPSIDE_DOWN = 2, BN_LANDSCAPE_LEFT = 4, BN_LANDSCAPE_RIGHT = 8 };
enum {
    BN_WANTS_PRESS = 1, BN_WANTS_HOVER = 2, BN_WANTS_ACTIVE = 4, BN_WANTS_FOCUS = 8, BN_WANTS_KEYS = 16,
    BN_WANTS_POINTER = 32, BN_WANTS_WHEEL = 64, BN_WANTS_CONTEXT = 128, BN_WANTS_DROP = 256,
    BN_WANTS_SCROLL = 512, BN_FOCUSABLE = 1024, BN_TAB_STOP = 2048, BN_DISABLED = 4096,
    BN_WINDOW_DRAG = 8192,
    /* Overlays: see native/node.blood. */
    BN_MODAL = 0x4000, BN_TAKES_FOCUS = 0x8000, BN_PASSIVE = 0x10000, BN_PRESS_THROUGH = 0x20000, BN_NO_POINTER = 0x40000,
    BN_WANTS_SELECT = 0x80000, BN_WANTS_LOAD = 0x100000, BN_WANTS_TEXT = 0x200000,
    BN_WANTS_ESCAPE = 0x400000, BN_WANTS_END = 0x800000, BN_WANTS_TOUCH = 0x1000000, /* these three for the core alone */
    BN_WANTS_PINCH = 0x2000000,        /* pinches on a touchpad, and the wheel while Ctrl is held */
    BN_WANTS_SCROLL_STATE = 0x4000000  /* BN_EV_SCROLLING */
};
/* A press on such a node sizes the window by this edge, or by the corner between two of them. */
#define BN_RESIZE_TOP 0x10000000u
#define BN_RESIZE_RIGHT 0x20000000u
#define BN_RESIZE_BOTTOM 0x40000000u
#define BN_RESIZE_LEFT 0x80000000u
#define BN_RESIZE_ANY 0xf0000000u
enum { BN_SHIFT = 1, BN_CTRL = 2, BN_ALT = 4, BN_SUPER = 8 };
enum {
    BN_ROLE_NONE, BN_ROLE_BUTTON, BN_ROLE_LINK, BN_ROLE_CHECKBOX, BN_ROLE_SWITCH, BN_ROLE_RADIO,
    BN_ROLE_RADIO_GROUP, BN_ROLE_SLIDER, BN_ROLE_PROGRESS, BN_ROLE_TEXT_FIELD, BN_ROLE_IMAGE,
    BN_ROLE_HEADING, BN_ROLE_LIST, BN_ROLE_LIST_ITEM, BN_ROLE_LISTBOX, BN_ROLE_OPTION,
    BN_ROLE_COMBOBOX, BN_ROLE_MENU, BN_ROLE_MENU_BAR, BN_ROLE_MENU_ITEM,
    BN_ROLE_MENU_ITEM_CHECKBOX, BN_ROLE_MENU_ITEM_RADIO, BN_ROLE_TAB, BN_ROLE_TAB_LIST,
    BN_ROLE_TAB_PANEL, BN_ROLE_DIALOG, BN_ROLE_ALERT_DIALOG, BN_ROLE_TOOLTIP, BN_ROLE_STATUS,
    BN_ROLE_ALERT, BN_ROLE_TABLE, BN_ROLE_ROW, BN_ROLE_CELL, BN_ROLE_COLUMN_HEADER,
    BN_ROLE_ROW_HEADER, BN_ROLE_GRID, BN_ROLE_TREE, BN_ROLE_TREE_ITEM, BN_ROLE_TOOLBAR,
    BN_ROLE_SEPARATOR, BN_ROLE_GROUP, BN_ROLE_REGION, BN_ROLE_NAVIGATION, BN_ROLE_SEARCH,
    BN_ROLE_FORM, BN_ROLE_DOCUMENT, BN_ROLE_CODE, BN_ROLE_FIGURE, BN_ROLE_METER,
    BN_ROLE_SPIN_BUTTON, BN_ROLE_IMAGE_BUTTON, BN_ROLE_KEYBOARD_KEY, BN_ROLE_STATIC_TEXT, BN_ROLE_SUMMARY,
    BN_ROLE_SCROLL_BAR, BN_ROLE_TIMER, BN_ROLE_ROW_GROUP
};
enum {
    BN_CURSOR_AUTO, BN_CURSOR_DEFAULT, BN_CURSOR_POINTER, BN_CURSOR_TEXT, BN_CURSOR_MOVE,
    BN_CURSOR_GRAB, BN_CURSOR_GRABBING, BN_CURSOR_NOT_ALLOWED, BN_CURSOR_WAIT, BN_CURSOR_PROGRESS,
    BN_CURSOR_CROSSHAIR, BN_CURSOR_HELP, BN_CURSOR_RESIZE_X, BN_CURSOR_RESIZE_Y,
    BN_CURSOR_RESIZE_NWSE, BN_CURSOR_RESIZE_NESW, BN_CURSOR_COL_RESIZE, BN_CURSOR_ROW_RESIZE,
    BN_CURSOR_ZOOM_IN, BN_CURSOR_ZOOM_OUT, BN_CURSOR_NONE,
    /* From here on only in BnRare: BnLook has the one before that is nearest. The first are for one edge or corner. */
    BN_CURSOR_RESIZE_N, BN_CURSOR_RESIZE_E, BN_CURSOR_RESIZE_S, BN_CURSOR_RESIZE_W,
    BN_CURSOR_RESIZE_NE, BN_CURSOR_RESIZE_NW, BN_CURSOR_RESIZE_SE, BN_CURSOR_RESIZE_SW,
    BN_CURSOR_ALIAS, BN_CURSOR_COPY, BN_CURSOR_NO_DROP, BN_CURSOR_CELL, BN_CURSOR_ALL_SCROLL,
    BN_CURSOR_VERTICAL_TEXT, BN_CURSOR_CONTEXT_MENU
};
enum {
    BN_BLEND_SOURCE_OVER, BN_BLEND_SOURCE_IN, BN_BLEND_SOURCE_OUT, BN_BLEND_SOURCE_ATOP,
    BN_BLEND_DESTINATION_OVER, BN_BLEND_DESTINATION_IN, BN_BLEND_DESTINATION_OUT,
    BN_BLEND_DESTINATION_ATOP, BN_BLEND_LIGHTER, BN_BLEND_COPY, BN_BLEND_XOR, BN_BLEND_MULTIPLY,
    BN_BLEND_SCREEN, BN_BLEND_OVERLAY, BN_BLEND_DARKEN, BN_BLEND_LIGHTEN, BN_BLEND_COLOR_DODGE,
    BN_BLEND_COLOR_BURN, BN_BLEND_HARD_LIGHT, BN_BLEND_SOFT_LIGHT, BN_BLEND_DIFFERENCE,
    BN_BLEND_EXCLUSION, BN_BLEND_HUE, BN_BLEND_SATURATION, BN_BLEND_COLOR, BN_BLEND_LUMINOSITY,
    BN_BLEND_PLUS_DARKER /* for boxes alone, as BN_BLEND_LIGHTER is lighter for them */
};
enum { BN_ALIGN_START, BN_ALIGN_CENTER, BN_ALIGN_END, BN_ALIGN_JUSTIFY };
enum { BN_LINE_SOLID, BN_LINE_DASHED, BN_LINE_DOTTED, BN_LINE_NONE };
enum { BN_FIT_CONTAIN, BN_FIT_COVER, BN_FIT_FILL, BN_FIT_NONE, BN_FIT_SCALE_DOWN };
enum { BN_ANIMATE_COLORS = 1, BN_ANIMATE_OPACITY = 2, BN_ANIMATE_TRANSFORM = 4, BN_ANIMATE_FRAME = 8, BN_ANIMATE_SHADOW = 16,
    BN_ANIMATE_CORNERS = 32, /* the corners, and how wide the lines around the box are */
    BN_ANIMATE_FILTER = 64, BN_ANIMATE_SHAPE = 128, BN_ANIMATE_MASK = 512 };

static inline const uint8_t *bn_take(BnIn *in, size_t n) {
    static const uint8_t zeros[8] = {0};
    if (in->bad || (size_t)(in->end - in->p) < n) {
        in->bad = 1;
        return n <= sizeof zeros ? zeros : NULL;
    }
    const uint8_t *at = in->p;
    in->p += n;
    return at;
}
static inline uint8_t bn_u8(BnIn *in) { return *bn_take(in, 1); }
static inline uint16_t bn_u16(BnIn *in) { uint16_t v; memcpy(&v, bn_take(in, 2), 2); return v; }
static inline uint32_t bn_u32(BnIn *in) { uint32_t v; memcpy(&v, bn_take(in, 4), 4); return v; }
static inline uint64_t bn_u64(BnIn *in) { uint64_t v; memcpy(&v, bn_take(in, 8), 8); return v; }
/* What is not a number is 0, and what no screen can hold is cut down, so that hosts can turn what
 * they read into whole numbers without looking. */
#define BN_MOST 1e7f
static inline float bn_f32(BnIn *in) {
    float v;
    memcpy(&v, bn_take(in, 4), 4);
    return v != v ? 0 : v > BN_MOST ? BN_MOST : v < -BN_MOST ? -BN_MOST : v;
}
static inline double bn_f64(BnIn *in) {
    double v;
    memcpy(&v, bn_take(in, 8), 8);
    return v - v == 0 ? v : 0;
}
/* The end of a range, which is infinite if it is open. */
static inline double bn_end(BnIn *in) {
    double v;
    memcpy(&v, bn_take(in, 8), 8);
    return v != v ? 0 : v;
}
static inline BnStr bn_str(BnIn *in) {
    BnStr s = {"", bn_u32(in)};
    const uint8_t *p = s.len ? bn_take(in, s.len) : NULL;
    if (p && !in->bad) s.p = (const char *)p;
    else s.len = 0;
    return s;
}

/* The next operation: its code, and in `op` its bytes, from which alone it is read. A host does nothing
 * for a code it does not know, and leaves what is left in `op`. BN_OP_END comes behind the last one, and
 * also, with `bad` set, if the buffer cannot be read on. */
static inline uint8_t bn_next_op(BnIn *in, BnIn *op) {
    uint8_t code = bn_u8(in);
    uint32_t n = code == BN_OP_END ? 0 : bn_u32(in);
    const uint8_t *p = n ? bn_take(in, n) : in->p;
    if (in->bad) { code = BN_OP_END; n = 0; p = in->p; }
    op->p = p;
    op->end = p + n;
    op->bad = 0;
    return code;
}

typedef struct { float x, y, w, h; } BnRect;
typedef struct { float top, right, bottom, left; } BnSides;
typedef struct { uint32_t color; float at; } BnStop;
typedef struct { uint8_t kind; /* 0 linear, 1 radial, 2 conic */ float angle, x, y; uint8_t repeating; uint16_t n; BnStop *stops; } BnGradient;
typedef struct { float x, y, blur, spread; uint32_t color; uint8_t inset; } BnShadow;
typedef struct { float x, y, scale_x, scale_y, rotate, skew_x, skew_y, origin_x, origin_y; } BnTransform;

/* A filter over all that a box draws, or over what is behind it: a blur with the radius in v[0], a matrix of
 * four rows for red, green, blue and alpha with an offset behind each, for channels from 0 to 1, or a shadow of
 * what is drawn with x, y and blur in v. */
enum { BN_FILTER_BLUR, BN_FILTER_COLORS, BN_FILTER_SHADOW };
typedef struct { uint8_t kind; float v[20]; uint32_t color; } BnFilter;
/* A length and a share of the box. */
typedef struct { float px, share; } BnOffset;
/* What a box is cut to, with all that is in it: how far each edge (top, right, bottom, left) moves in and the
 * corners, or points joined by lines, x and y in turn. */
enum { BN_SHAPE_INSET, BN_SHAPE_POLYGON, BN_SHAPE_POLYGON_EVEN_ODD };
typedef struct { uint8_t kind; BnOffset inset[4]; float radius[4]; uint16_t n; BnOffset *points; } BnShape;
/* The last step applies first. Angles are degrees, moves are points. */
enum { BN_STEP_MOVE_X, BN_STEP_MOVE_Y, BN_STEP_SCALE, BN_STEP_SCALE_X, BN_STEP_SCALE_Y, BN_STEP_ROTATE, BN_STEP_ROTATE_X,
    BN_STEP_ROTATE_Y, BN_STEP_SKEW_X, BN_STEP_SKEW_Y, BN_STEP_PERSPECTIVE };
typedef struct { uint8_t kind; float by; } BnTransformStep;
/* How some of what changes does so, in place of the times of the look: the last one that has a group in `props`
 * counts. With a stiffness it moves on a spring and `ms` and `easing` say nothing. */
typedef struct { float ms, delay; uint32_t props; float easing[4]; float stiffness, damping, mass; } BnTiming;
enum { BN_KEYFRAMES_SPIN, BN_KEYFRAMES_PING, BN_KEYFRAMES_PULSE, BN_KEYFRAMES_BOUNCE };
enum { BN_MATERIAL_NONE, BN_MATERIAL_ULTRA_THIN, BN_MATERIAL_THIN, BN_MATERIAL_REGULAR, BN_MATERIAL_THICK, BN_MATERIAL_CHROME };
enum { BN_MAC_NONE, BN_MAC_TITLEBAR, BN_MAC_SELECTION, BN_MAC_MENU, BN_MAC_POPOVER, BN_MAC_SIDEBAR, BN_MAC_HEADER_VIEW, BN_MAC_SHEET,
    BN_MAC_WINDOW_BACKGROUND, BN_MAC_HUD_WINDOW, BN_MAC_FULL_SCREEN_UI, BN_MAC_TOOL_TIP, BN_MAC_CONTENT_BACKGROUND,
    BN_MAC_UNDER_WINDOW_BACKGROUND, BN_MAC_UNDER_PAGE_BACKGROUND };
enum { BN_MAC_ALWAYS, BN_MAC_WITH_WINDOW, BN_MAC_NEVER };
/* What only few platforms have, and nothing where it is 0. */
typedef struct {
    uint8_t cursor;                 /* BN_CURSOR_* in place of the one of the look, if it is not BN_CURSOR_AUTO */
    uint8_t glass, glass_clear, glass_interactive;
    uint32_t glass_tint;            /* 0: none */
    uint8_t material;               /* BN_MATERIAL_* */
    uint8_t mac, mac_behind_window, mac_active; /* BN_MAC_* */
    uint8_t ripple, ripple_borderless, ripple_foreground;
    uint32_t ripple_color;          /* 0: the system's */
    float ripple_radius;            /* 0: as far as the box goes */
    float elevation;
    uint8_t blur_behind_window;
} BnMore;
/* What few boxes have. A host leaves out what it cannot do. */
typedef struct {
    uint16_t n_filters, n_backdrop, n_steps, n_timings;
    BnFilter *filters;     /* take the place of `blur` */
    BnFilter *backdrop;
    uint8_t blend;         /* BN_BLEND_* with what is behind the box; BN_BLEND_PLUS_DARKER is one more */
    uint8_t shaped, masked, animation, bg_in_text, smooth, back_hidden;
    uint8_t presses;       /* 1: they go through the box but not through what is in it, 2: nothing in it gets them */
    BnShape shape;
    BnGradient mask;       /* the box shows as far as this is opaque */
    BnTransformStep *steps;         /* the whole transform, in place of `transform`, around the same origin */
    float perspective;     /* how far the eye is from what is in the box, 0 for no depth */
    uint8_t keyframes;
    float ms, delay, easing[4], fps;
    uint32_t times;        /* 0 for ever */
    BnTiming *timings;
    uint32_t accent;       /* of the platform's own controls */
    BnMore more;
} BnRare;

typedef struct {
    uint32_t bg;
    uint16_t n_gradients, n_shadows;
    BnGradient *gradients;
    BnShadow *shadows;
    float radius[4]; /* top left, top right, bottom right, bottom left */
    uint8_t border_style;
    BnSides border;
    uint32_t border_color[4]; /* top, right, bottom, left */
    uint8_t outline_style;
    float outline_width, outline_offset;
    uint32_t outline_color;
    float opacity, blur;
    uint8_t clip, hidden, inert, cursor, transformed;
    BnTransform transform;
    uint8_t animated;
    float ms, delay;
    uint32_t animate; /* BN_ANIMATE_* */
    float easing[4];
    BnRare *rare;     /* NULL for most, and for all where BN_KNOWS_RARE is not defined before this file */
} BnLook;

static inline void bn_rare_free(BnRare *r) {
    if (!r) return;
    free(r->filters);
    free(r->backdrop);
    free(r->shape.points);
    free(r->mask.stops);
    free(r->steps);
    free(r->timings);
    free(r);
}

static inline void bn_look_free(BnLook *l) {
    bn_rare_free(l->rare);
    l->rare = NULL;
    for (int i = 0; i < l->n_gradients; i++) free(l->gradients[i].stops);
    free(l->gradients);
    free(l->shadows);
    l->gradients = NULL;
    l->shadows = NULL;
    l->n_gradients = l->n_shadows = 0;
}

static inline void bn_look_plain(BnLook *l) {
    memset(l, 0, sizeof *l);
    l->opacity = 1;
    l->transform.scale_x = l->transform.scale_y = 1;
    l->transform.origin_x = l->transform.origin_y = 0.5f;
}

static inline BnStop *bn_stops(BnIn *in, uint16_t *n) {
    *n = bn_u16(in);
    if ((size_t)(in->end - in->p) < (size_t)*n * 8) in->bad = 1;
    if (in->bad) *n = 0;
    BnStop *s = (BnStop *)calloc(*n ? *n : 1, sizeof *s);
    for (int i = 0; i < *n; i++) { s[i].color = bn_u32(in); s[i].at = bn_f32(in); }
    return s;
}

static inline BnGradient bn_read_gradient(BnIn *in) {
    BnGradient g;
    g.kind = bn_u8(in); g.angle = bn_f32(in); g.x = bn_f32(in); g.y = bn_f32(in);
    g.repeating = bn_u8(in);
    g.stops = bn_stops(in, &g.n);
    return g;
}

static inline void bn_easing(BnIn *in, float e[4]) { for (int i = 0; i < 4; i++) e[i] = bn_f32(in); }
static inline BnOffset bn_offset(BnIn *in) { BnOffset o; o.px = bn_f32(in); o.share = bn_f32(in); return o; }

/* Room for as many things of `size` bytes as a count says, each of which takes at least `least` bytes. */
static inline void *bn_list(BnIn *in, uint16_t *n, size_t size, size_t least) {
    *n = bn_u16(in);
    if ((size_t)(in->end - in->p) < (size_t)*n * least) in->bad = 1;
    if (in->bad) *n = 0;
    return calloc(*n ? *n : 1, size);
}

static inline BnFilter *bn_filters(BnIn *in, uint16_t *n) {
    BnFilter *f = (BnFilter *)bn_list(in, n, sizeof *f, 5);
    for (int i = 0; i < *n; i++) {
        f[i].kind = bn_u8(in);
        int count = f[i].kind == BN_FILTER_COLORS ? 20 : f[i].kind == BN_FILTER_SHADOW ? 3 : 1;
        for (int k = 0; k < count; k++) f[i].v[k] = bn_f32(in);
        if (f[i].kind == BN_FILTER_SHADOW) f[i].color = bn_u32(in);
    }
    return f;
}

static inline BnMore bn_more_of(BnIn *in) {
    BnMore m;
    memset(&m, 0, sizeof m);
    uint32_t f = bn_u32(in);
    if (f & 1) m.cursor = bn_u8(in);
    if (f & 2) {
        uint8_t how = bn_u8(in);
        m.glass = 1; m.glass_clear = how & 1; m.glass_interactive = (how & 2) != 0;
        m.glass_tint = bn_u32(in);
        if (!(how & 4)) m.glass_tint = 0;
    }
    if (f & 4) m.material = (uint8_t)(1 + bn_u8(in));
    if (f & 8) { m.mac = (uint8_t)(1 + bn_u8(in)); m.mac_behind_window = bn_u8(in); m.mac_active = bn_u8(in); }
    if (f & 16) {
        uint8_t how = bn_u8(in);
        m.ripple = 1; m.ripple_borderless = how & 1; m.ripple_foreground = (how & 2) != 0;
        m.ripple_color = bn_u32(in); m.ripple_radius = bn_f32(in);
        if (!(how & 4)) m.ripple_color = 0;
        if (!(how & 8)) m.ripple_radius = 0;
    }
    if (f & 32) m.elevation = bn_f32(in);
    m.blur_behind_window = (f & 64) != 0;
    return m;
}

static inline BnRare *bn_rare(BnIn *in, uint32_t f) {
    BnRare *r = (BnRare *)calloc(1, sizeof *r);
    if (f & 0x4000) r->filters = bn_filters(in, &r->n_filters);
    if (f & 0x8000) r->backdrop = bn_filters(in, &r->n_backdrop);
    if (f & 0x10000) r->blend = bn_u8(in);
    if (f & 0x20000) {
        r->shaped = 1;
        r->shape.kind = bn_u8(in);
        if (r->shape.kind == BN_SHAPE_INSET) {
            for (int i = 0; i < 4; i++) r->shape.inset[i] = bn_offset(in);
            for (int i = 0; i < 4; i++) r->shape.radius[i] = bn_f32(in);
        } else {
            r->shape.points = (BnOffset *)bn_list(in, &r->shape.n, 2 * sizeof(BnOffset), 16);
            for (int i = 0; i < 2 * r->shape.n; i++) r->shape.points[i] = bn_offset(in);
        }
    }
    if (f & 0x40000) { r->masked = 1; r->mask = bn_read_gradient(in); }
    if (f & 0x80000) {
        r->steps = (BnTransformStep *)bn_list(in, &r->n_steps, sizeof *r->steps, 5);
        for (int i = 0; i < r->n_steps; i++) { r->steps[i].kind = bn_u8(in); r->steps[i].by = bn_f32(in); }
    }
    if (f & 0x100000) r->perspective = bn_f32(in);
    if (f & 0x200000) {
        r->animation = 1;
        r->keyframes = bn_u8(in); r->ms = bn_f32(in); r->delay = bn_f32(in); bn_easing(in, r->easing);
        r->times = bn_u32(in); r->fps = bn_f32(in);
    }
    if (f & 0x400000) {
        r->timings = (BnTiming *)bn_list(in, &r->n_timings, sizeof *r->timings, 40);
        for (int i = 0; i < r->n_timings; i++) {
            BnTiming *t = &r->timings[i];
            t->ms = bn_f32(in); t->delay = bn_f32(in); t->props = bn_u32(in); bn_easing(in, t->easing);
            t->stiffness = bn_f32(in); t->damping = bn_f32(in); t->mass = bn_f32(in);
        }
    }
    if (f & 0x800000) r->accent = bn_u32(in);
    r->bg_in_text = (f & 0x1000000) != 0;
    r->smooth = (f & 0x2000000) != 0;
    r->back_hidden = (f & 0x4000000) != 0;
    r->presses = f & 0x8000000 ? 1 : f & 0x10000000 ? 2 : 0;
    if (f & 0x20000000) r->more = bn_more_of(in);
    return r;
}

/* The result belongs to the caller: end it with bn_look_free. */
static inline BnLook bn_look(BnIn *in) {
    BnLook l;
    bn_look_plain(&l);
    uint32_t f = bn_u32(in);
    if (f & 1) l.bg = bn_u32(in);
    if (f & 2) {
        uint16_t n = bn_u16(in);
        l.gradients = (BnGradient *)calloc(n ? n : 1, sizeof *l.gradients);
        for (; l.n_gradients < n && !in->bad; l.n_gradients++) {
            l.gradients[l.n_gradients] = bn_read_gradient(in);
        }
    }
    if (f & 4) for (int i = 0; i < 4; i++) l.radius[i] = bn_f32(in);
    if (f & 8) {
        l.border_style = bn_u8(in);
        l.border.top = bn_f32(in); l.border.right = bn_f32(in); l.border.bottom = bn_f32(in); l.border.left = bn_f32(in);
        for (int i = 0; i < 4; i++) l.border_color[i] = bn_u32(in);
    }
    if (f & 16) {
        uint16_t n = bn_u16(in);
        l.shadows = (BnShadow *)calloc(n ? n : 1, sizeof *l.shadows);
        for (; l.n_shadows < n && !in->bad; l.n_shadows++) {
            BnShadow *s = &l.shadows[l.n_shadows];
            s->x = bn_f32(in); s->y = bn_f32(in); s->blur = bn_f32(in); s->spread = bn_f32(in);
            s->color = bn_u32(in); s->inset = bn_u8(in);
        }
    }
    if (f & 32) { l.outline_style = bn_u8(in); l.outline_width = bn_f32(in); l.outline_offset = bn_f32(in); l.outline_color = bn_u32(in); }
    if (f & 64) l.opacity = bn_f32(in);
    l.clip = (f & 128) != 0;
    if (f & 256) {
        BnTransform *t = &l.transform;
        l.transformed = 1;
        t->x = bn_f32(in); t->y = bn_f32(in); t->scale_x = bn_f32(in); t->scale_y = bn_f32(in); t->rotate = bn_f32(in);
        t->skew_x = bn_f32(in); t->skew_y = bn_f32(in); t->origin_x = bn_f32(in); t->origin_y = bn_f32(in);
    }
    if (f & 512) l.blur = bn_f32(in);
    if (f & 1024) l.cursor = bn_u8(in);
    l.hidden = (f & 2048) != 0;
    l.inert = (f & 4096) != 0;
    if (f & 8192) {
        l.animated = 1;
        l.ms = bn_f32(in); l.delay = bn_f32(in); l.animate = bn_u32(in);
        bn_easing(in, l.easing);
    }
    if (f & ~0x3fffu) l.rare = bn_rare(in, f);
#ifndef BN_KNOWS_RARE
    /* A host that knows nothing of it may copy a look and free both. */
    bn_rare_free(l.rare);
    l.rare = NULL;
#endif
    return l;
}

typedef struct {
    uint32_t color; /* 0: the system's text color */
    float size;     /* 0: the system's */
    uint16_t weight;
    uint8_t italic;
    float line_height, spacing;
    uint8_t decoration; /* 1 underline, 2 strike, 3 both */
    uint8_t text_case;  /* 1 upper, 2 lower, 3 capitalize */
    uint32_t bg;
    BnStr family;
} BnTextStyle;

static inline BnTextStyle bn_text_style(BnIn *in) {
    BnTextStyle t;
    t.color = bn_u32(in); t.size = bn_f32(in); t.weight = bn_u16(in); t.italic = bn_u8(in);
    t.line_height = bn_f32(in); t.spacing = bn_f32(in); t.decoration = bn_u8(in); t.text_case = bn_u8(in);
    t.bg = bn_u32(in); t.family = bn_str(in);
    return t;
}

/* What the letters of few texts have besides. `n_*` say how often to read: a shadow with bn_letter_shadow, a
 * feature with bn_feature, an axis with bn_axis, each from a copy of its list. */
typedef struct {
    uint8_t clear;                 /* not drawn, but they take their room */
    uint8_t pretty;                /* no single word on the last line */
    uint8_t antialiased;           /* for macOS: lighter */
    uint8_t runs;                  /* 0 by the first letter with a direction, 1 to the right, 2 to the left */
    uint8_t lined;                 /* something is said of the lines under and through it: */
    uint32_t line_color;           /* 0: the text's */
    uint8_t line_form;             /* BN_FORM_* */
    float line_width;              /* 0: the font's */
    uint8_t offset; float line_offset; /* if `offset`: how far below the baseline the line under it is */
    uint8_t raise;                 /* BN_RAISE_* */
    float raise_by, indent;
    uint32_t selection, caret;     /* 0: the system's */
    uint16_t n_shadows, n_features, n_axes;
    BnIn shadows, features, axes;
    BnStr lang;                    /* of these letters, as `ja` or `de-AT`; empty: the system's */
    float bg_radius, bg_pad_x, bg_pad_y; /* of the box behind them, `bg` */
    uint8_t copied; BnStr copies;  /* if `copied`: what a copy of the text has in place of the span */
} BnLetters;
enum { BN_FORM_SOLID, BN_FORM_DOUBLE, BN_FORM_DOTTED, BN_FORM_DASHED, BN_FORM_WAVY };
/* The last two by so many points, and by a share of the height of the line. */
enum { BN_RAISE_NONE, BN_RAISE_SUB, BN_RAISE_SUPER, BN_RAISE_TOP, BN_RAISE_BOTTOM, BN_RAISE_MIDDLE, BN_RAISE_POINTS, BN_RAISE_SHARE };
typedef struct { BnStr tag; uint32_t value; } BnFeature;
typedef struct { BnStr tag; float value; } BnAxis;
static inline BnFeature bn_feature(BnIn *in) { BnFeature f; f.tag = bn_str(in); f.value = bn_u32(in); return f; }
static inline BnAxis bn_axis(BnIn *in) { BnAxis a; a.tag = bn_str(in); a.value = bn_f32(in); return a; }
static inline BnShadow bn_letter_shadow(BnIn *in) {
    BnShadow s;
    s.x = bn_f32(in); s.y = bn_f32(in); s.blur = bn_f32(in); s.color = bn_u32(in);
    s.spread = 0; s.inset = 0;
    return s;
}
static inline BnLetters bn_letters(BnIn *in) {
    BnLetters l;
    memset(&l, 0, sizeof l);
    uint32_t f = bn_u32(in);
    if (f & 1) {
        l.lined = 1;
        l.line_color = bn_u32(in); l.line_form = bn_u8(in); l.line_width = bn_f32(in);
        l.offset = bn_u8(in); l.line_offset = bn_f32(in);
    }
    if (f & 2) { l.n_shadows = bn_u16(in); l.shadows = *in; for (int i = 0; i < l.n_shadows && !in->bad; i++) bn_letter_shadow(in); }
    if (f & 4) { l.raise = bn_u8(in); l.raise_by = bn_f32(in); }
    if (f & 8) l.indent = bn_f32(in);
    if (f & 16) { l.n_features = bn_u16(in); l.features = *in; for (int i = 0; i < l.n_features && !in->bad; i++) bn_feature(in); }
    if (f & 32) { l.n_axes = bn_u16(in); l.axes = *in; for (int i = 0; i < l.n_axes && !in->bad; i++) bn_axis(in); }
    if (f & 64) l.selection = bn_u32(in);
    if (f & 128) l.caret = bn_u32(in);
    l.clear = (f & 256) != 0; l.pretty = (f & 512) != 0; l.antialiased = (f & 1024) != 0;
    l.runs = f & 2048 ? 1 : f & 4096 ? 2 : 0;
    if (f & 0x2000) l.lang = bn_str(in);
    if (f & 0x4000) { l.bg_radius = bn_f32(in); l.bg_pad_x = bn_f32(in); l.bg_pad_y = bn_f32(in); }
    if (f & 0x8000) { l.copied = 1; l.copies = bn_str(in); }
    if (in->bad) memset(&l, 0, sizeof l);
    return l;
}

/* Whether there is more to read. */
static inline int bn_more(const BnIn *in) { return !in->bad && in->p < in->end; }

/* Followed by `spans` times bn_span, and then by bn_text_more. */
typedef struct { uint8_t align; uint32_t lines; uint8_t selectable, wrap; uint32_t spans; } BnText;
typedef struct { BnStr text, link; BnTextStyle style; } BnSpan;
static inline BnText bn_text(BnIn *in) {
    BnText t;
    t.align = bn_u8(in); t.lines = bn_u32(in); t.selectable = bn_u8(in); t.wrap = bn_u8(in); t.spans = bn_u32(in);
    return t;
}
static inline BnSpan bn_span(BnIn *in) {
    BnSpan s;
    s.text = bn_str(in); s.link = bn_str(in); s.style = bn_text_style(in);
    return s;
}

/* How a text ends that has more lines than it may, or that does not fit into its line. */
enum { BN_CUT_END, BN_CUT_START, BN_CUT_MIDDLE, BN_CUT_CLIP };
/* `at` is where the lines are in a box that is higher: 0 at the top, 1 at the bottom. Behind it come `n` times the
 * number of a span and its bn_letters, and then, if there are any, how many spans (u16) are holes, which other
 * views lie in, each with bn_hole. Its text is U+FFFC. The middle of a hole is in the middle of the letters of its
 * line, and nothing is drawn there. */
typedef struct { uint8_t cut; float at; uint16_t n; } BnTextMore;
static inline BnTextMore bn_text_more(BnIn *in) {
    BnTextMore m = {0, 0, 0};
    if (!bn_more(in)) return m;
    m.cut = bn_u8(in); m.at = bn_f32(in); m.n = bn_u16(in);
    return m;
}

typedef struct { uint32_t span; float w, h; } BnHole;
static inline BnHole bn_hole(BnIn *in) { BnHole h; h.span = bn_u32(in); h.w = bn_f32(in); h.h = bn_f32(in); return h; }

/* A picture that the app hands over: the content of a file, or `pixels`, then w * h * 4 bytes in rows from the top without
 * gaps, red, green, blue and alpha, which the others are not multiplied by. */
typedef struct { uint8_t pixels; uint32_t w, h, len; const uint8_t *bytes; } BnPicture;
static inline BnPicture bn_picture(BnIn *in) {
    BnPicture p;
    p.pixels = bn_u8(in); p.w = bn_u32(in); p.h = bn_u32(in); p.len = bn_u32(in);
    p.bytes = p.len ? bn_take(in, p.len) : in->p;
    if (in->bad || (p.pixels && (uint64_t)p.w * p.h * 4 != p.len)) p.w = p.h = p.len = 0;
    return p;
}

/* A font that the app hands over, by the path of its file or as the content of one, then with `bytes`. `family` is what
 * texts call it, or nothing for the name in it. */
typedef struct {
    BnStr family;
    uint16_t weight;        /* 0: what the font says, or all that a variable one can be */
    uint8_t slant;          /* 0: what the font says, 1 upright, 2 italic */
    BnStr path;
    uint32_t len; const uint8_t *bytes;
} BnFont;
static inline BnFont bn_kept_font(BnIn *in) {
    BnFont f = {{"", 0}, 0, 0, {"", 0}, 0, NULL};
    f.family = bn_str(in); f.weight = bn_u16(in); f.slant = bn_u8(in);
    if (!bn_u8(in)) { f.path = bn_str(in); return f; }
    f.len = bn_u32(in);
    f.bytes = bn_take(in, f.len);
    return f;
}

/* `x` and `y` are where the picture is in its box: a length, and a share of the room that is left, which is below
 * 0 for a picture that is larger. `hard` shows its pixels as squares. `blur` is a radius: the picture itself is blurred,
 * and the edge of its box stays sharp. */
typedef struct { uint8_t fit; uint32_t tint; float density; BnStr uri; BnOffset x, y; uint8_t hard; float blur; } BnImage;
static inline BnImage bn_image(BnIn *in) {
    BnImage i;
    i.fit = bn_u8(in); i.tint = bn_u32(in); i.density = bn_f32(in); i.uri = bn_str(in);
    i.x.px = i.y.px = 0;
    i.x.share = i.y.share = 0.5f;
    i.hard = 0;
    i.blur = 0;
    if (bn_more(in)) { i.x = bn_offset(in); i.y = bn_offset(in); i.hard = bn_u8(in); }
    if (bn_more(in)) i.blur = bn_f32(in);
    return i;
}

/* purpose: 0 text, 1 password, 2 email, 3 number, 4 phone, 5 url, 6 search */
typedef struct { uint8_t purpose, align, multiline, read_only; uint32_t max_len, hint_color; BnTextStyle style; BnStr hint, text; BnLetters letters; } BnField;
static inline BnField bn_field(BnIn *in) {
    BnField f;
    f.purpose = bn_u8(in); f.align = bn_u8(in); f.multiline = bn_u8(in); f.read_only = bn_u8(in);
    f.max_len = bn_u32(in); f.hint_color = bn_u32(in); f.style = bn_text_style(in); f.hint = bn_str(in); f.text = bn_str(in);
    if (bn_more(in)) f.letters = bn_letters(in);
    else memset(&f.letters, 0, sizeof f.letters);
    return f;
}

typedef struct { uint8_t kind; double value, lo, hi; BnStr label; } BnControl;
static inline BnControl bn_control(BnIn *in) {
    BnControl c;
    c.kind = bn_u8(in); c.value = bn_f64(in); c.lo = bn_f64(in); c.hi = bn_f64(in); c.label = bn_str(in);
    return c;
}

/* What an attribute of a node of BN_KIND_NATIVE is set to, or something in one. `text` is for BN_VALUE_TEXT and
 * BN_VALUE_BYTES. A list or fields have `n` in them, to be read from a copy of `in`: with bn_value for a list, and with bn_str
 * and then bn_value for fields, or by name with bn_named. */
enum { BN_VALUE_NONE, BN_VALUE_FLAG, BN_VALUE_NUMBER, BN_VALUE_TEXT, BN_VALUE_COLOR, BN_VALUE_BYTES, BN_VALUE_LIST, BN_VALUE_FIELDS };
typedef struct { uint8_t kind, flag; double number; uint32_t color; BnStr text; uint32_t n; BnIn in; } BnValue;

static inline BnValue bn_value_in(BnIn *in, int deep) {
    BnValue v;
    memset(&v, 0, sizeof v);
    v.text.p = "";
    v.kind = bn_u8(in);
    /* The core never writes them deeper than this. */
    if (deep > 40 || v.kind > BN_VALUE_FIELDS) in->bad = 1;
    if (in->bad) { v.kind = BN_VALUE_NONE; return v; }
    if (v.kind == BN_VALUE_FLAG) v.flag = bn_u8(in);
    if (v.kind == BN_VALUE_NUMBER) v.number = bn_f64(in);
    if (v.kind == BN_VALUE_COLOR) v.color = bn_u32(in);
    if (v.kind == BN_VALUE_TEXT || v.kind == BN_VALUE_BYTES) v.text = bn_str(in);
    if (v.kind == BN_VALUE_LIST || v.kind == BN_VALUE_FIELDS) {
        v.n = bn_u32(in);
        v.in = *in;
        for (uint32_t i = 0; i < v.n && !in->bad; i++) {
            if (v.kind == BN_VALUE_FIELDS) bn_str(in);
            bn_value_in(in, deep + 1);
        }
        v.in.end = in->p;
        if (in->bad) v.n = 0;
    }
    return v;
}
static inline BnValue bn_value(BnIn *in) { return bn_value_in(in, 0); }
/* What comes with a command: the same as a value of BN_VALUE_FIELDS. */
static inline BnValue bn_fields(BnIn *in) {
    BnValue v;
    memset(&v, 0, sizeof v);
    v.kind = BN_VALUE_FIELDS;
    v.text.p = "";
    v.n = bn_u32(in);
    v.in = *in;
    for (uint32_t i = 0; i < v.n && !in->bad; i++) { bn_str(in); bn_value_in(in, 1); }
    v.in.end = in->p;
    if (in->bad) v.n = 0;
    return v;
}
static inline int bn_is(BnStr s, const char *name) { return s.len == strlen(name) && memcmp(s.p, name, s.len) == 0; }
/* What is called `name` in fields, BN_VALUE_NONE if nothing is. The last one of a name counts. */
static inline BnValue bn_named(BnValue v, const char *name) {
    BnValue out;
    memset(&out, 0, sizeof out);
    out.text.p = "";
    if (v.kind != BN_VALUE_FIELDS) return out;
    for (uint32_t i = 0; i < v.n; i++) {
        BnStr k = bn_str(&v.in);
        BnValue x = bn_value(&v.in);
        if (bn_is(k, name)) out = x;
    }
    return out;
}

/* Writes the text of BN_EV_TOLD: the name of what happened, then names and values.
 *
 *     BnTell t = bn_tell("moved");
 *     bn_tell_number(&t, "lat", 52.5);
 *     bn_tell_open(&t, "marks", '['); ... bn_tell_shut(&t, ']');
 *     push(node, BN_EV_TOLD, bn_tell_text(&t));   // "" if there was no memory for it
 *     bn_tell_free(&t);
 *
 * In a list the names are "". Fields within it are opened with '{' and shut with '}'. */
typedef struct { char *p; size_t len, room; int bad; } BnTell;
static inline void bn_tell_put(BnTell *t, const char *s, size_t n) {
    if (t->bad) return;
    if (t->len + n + 1 > t->room) {
        size_t room = (t->len + n + 1) * 2;
        char *p = (char *)realloc(t->p, room);
        if (!p) { t->bad = 1; return; }
        t->p = p;
        t->room = room;
    }
    /* What parts them stays out of what they say. */
    for (size_t i = 0; i < n; i++) t->p[t->len++] = s[i] == '\x1f' || !s[i] ? ' ' : s[i];
    t->p[t->len] = 0;
}
static inline void bn_tell_part(BnTell *t, const char *name, const char *kind, const char *s, size_t n) {
    if (t->bad) return;
    if (*name) { bn_tell_put(t, " ", 1); if (!t->bad) t->p[t->len - 1] = '\x1f'; bn_tell_put(t, name, strlen(name)); }
    bn_tell_put(t, " ", 1);
    if (!t->bad) t->p[t->len - 1] = '\x1f';
    bn_tell_put(t, kind, strlen(kind));
    bn_tell_put(t, s, n);
}
static inline BnTell bn_tell(const char *what) {
    BnTell t = {NULL, 0, 0, 0};
    bn_tell_put(&t, what, strlen(what));
    return t;
}
static inline void bn_tell_flag(BnTell *t, const char *name, int on) { bn_tell_part(t, name, on ? "y" : "n", "", 0); }
static inline void bn_tell_string(BnTell *t, const char *name, const char *s) { bn_tell_part(t, name, "t", s ? s : "", s ? strlen(s) : 0); }
static inline void bn_tell_none(BnTell *t, const char *name) { bn_tell_part(t, name, "-", "", 0); }
/* The point is a point, whatever the locale of the program says. */
static inline void bn_tell_number(BnTell *t, const char *name, double x) {
    char raw[48], s[48];
    size_t n = 0;
    snprintf(raw, sizeof raw, "%.17g", x - x == 0 ? x : 0.0);
    for (const char *c = raw; *c; c++) {
        int plain = (*c >= '0' && *c <= '9') || *c == '-' || *c == '+' || *c == 'e';
        if (plain || !n || s[n - 1] != '.') s[n++] = plain ? *c : '.';
    }
    bn_tell_part(t, name, "#", s, n);
}
static inline void bn_tell_color(BnTell *t, const char *name, uint32_t rgba) {
    char s[16];
    int n = snprintf(s, sizeof s, "%lu", (unsigned long)rgba);
    bn_tell_part(t, name, "c", s, (size_t)n);
}
static inline void bn_tell_open(BnTell *t, const char *name, char how) { bn_tell_part(t, name, how == '[' ? "[" : "{", "", 0); }
static inline void bn_tell_shut(BnTell *t, char how) { bn_tell_part(t, "", how == ']' ? "]" : "}", "", 0); }
static inline const char *bn_tell_text(const BnTell *t) { return t->bad || !t->p ? "" : t->p; }
static inline void bn_tell_free(BnTell *t) { free(t->p); memset(t, 0, sizeof *t); }

/* The content of a node that scrolls. */
typedef struct {
    uint8_t x, y, bars;
    uint8_t by_user;       /* 0: only the app scrolls it */
    uint8_t bounce;        /* past its edges: 0 as the platform does, 1 always, 2 never */
    uint8_t smooth_wheel;  /* steps of the wheel glide */
    float wheel;           /* points for a step of the wheel, 0 for the system's */
    float fling;           /* the part of its speed that a fling keeps in a millisecond, 0 for the platform's */
    BnSides bar_inset;     /* keeps the bars so far from the edges */
    float zoom_min, zoom_max; /* the user may zoom between these, both 1 if not */
    uint8_t drag_keyboard; /* a drag: 0 leaves the keyboard on the screen, 1 puts it away, 2 takes it along */
    uint8_t tap_keyboard;  /* a tap: 0 as the platform does, 1 puts it away, 2 only if nothing is pressed, 3 leaves it */
    uint8_t snap;          /* where a finger leaves it: 0 anywhere, 1 at multiples of its size, one at a time, 2 at multiples of
                            * `snap_by` points, `snap_from` farther. Down if it scrolls that way, else to the side */
    float snap_by, snap_from;
} BnScroll;
static inline BnScroll bn_scroll(BnIn *in) {
    BnScroll s;
    s.x = bn_u8(in); s.y = bn_u8(in); s.bars = bn_u8(in); s.by_user = bn_u8(in); s.bounce = bn_u8(in); s.smooth_wheel = bn_u8(in);
    s.wheel = bn_f32(in); s.fling = bn_f32(in);
    s.bar_inset.top = bn_f32(in); s.bar_inset.right = bn_f32(in); s.bar_inset.bottom = bn_f32(in); s.bar_inset.left = bn_f32(in);
    s.zoom_min = bn_f32(in); s.zoom_max = bn_f32(in); s.drag_keyboard = bn_u8(in); s.tap_keyboard = bn_u8(in);
    s.snap = 0; s.snap_by = s.snap_from = 0;
    if (bn_more(in)) { s.snap = bn_u8(in); s.snap_by = bn_f32(in); s.snap_from = bn_f32(in); }
    return s;
}

/* What fingers do on a node. */
enum { BN_WAY_LEFT = 1, BN_WAY_RIGHT = 2, BN_WAY_UP = 4, BN_WAY_DOWN = 8 };
/* What of it can be pointed at: as usual; all but itself; nothing in it; all of it, whatever is around it. */
enum { BN_FINDS_AUTO, BN_FINDS_INSIDE, BN_FINDS_ITSELF, BN_FINDS_ALL };
typedef struct {
    BnSides slop;    /* it takes presses and fingers so far beyond its edges */
    uint8_t ways;    /* BN_WAY_*: a finger that goes there may be a drag of the app's */
    uint8_t for_good; /* every finger that goes down on it is the node's alone */
    uint8_t leaves;  /* BN_WAY_*: with `for_good`, a finger that goes there scrolls what is around the node after all */
    float long_ms;   /* holding it so long is a long press, 0 if it is none */
    uint8_t finds;   /* BN_FINDS_* */
    uint8_t first;   /* a finger that goes one of its `ways` is not for what scrolls inside of it, even if that could */
} BnTouch;
static inline BnTouch bn_touch(BnIn *in) {
    BnTouch t;
    t.slop.top = bn_f32(in); t.slop.right = bn_f32(in); t.slop.bottom = bn_f32(in); t.slop.left = bn_f32(in);
    uint8_t w = bn_u8(in);
    t.ways = w & 15; t.leaves = w >> 4; t.for_good = bn_u8(in); t.long_ms = bn_f32(in); t.finds = bn_u8(in);
    t.first = bn_more(in) ? bn_u8(in) : 0;
    return t;
}

/* What typing into a node is like. BN_KEYS_NONE brings no keyboard to the screen. */
enum {
    BN_KEYS_AUTO, BN_KEYS_TEXT, BN_KEYS_EMAIL, BN_KEYS_URL, BN_KEYS_PHONE, BN_KEYS_DIGITS,
    BN_KEYS_DECIMAL, BN_KEYS_SIGNED, BN_KEYS_SEARCH, BN_KEYS_NONE
};
enum { BN_CAPS_AUTO, BN_CAPS_NONE, BN_CAPS_SENTENCES, BN_CAPS_WORDS, BN_CAPS_ALL };
enum { BN_RETURN_AUTO, BN_RETURN_RETURN, BN_RETURN_DONE, BN_RETURN_GO, BN_RETURN_NEXT, BN_RETURN_SEARCH, BN_RETURN_SEND };
enum {
    BN_FILL_AUTO, BN_FILL_OFF, BN_FILL_NAME, BN_FILL_GIVEN_NAME, BN_FILL_FAMILY_NAME, BN_FILL_NICKNAME, BN_FILL_USERNAME,
    BN_FILL_PASSWORD, BN_FILL_NEW_PASSWORD, BN_FILL_ONE_TIME_CODE, BN_FILL_EMAIL, BN_FILL_PHONE, BN_FILL_ORGANIZATION,
    BN_FILL_JOB_TITLE, BN_FILL_STREET_ADDRESS, BN_FILL_CITY, BN_FILL_REGION, BN_FILL_POSTAL_CODE, BN_FILL_COUNTRY,
    BN_FILL_CARD_NAME, BN_FILL_CARD_NUMBER, BN_FILL_CARD_EXPIRY, BN_FILL_CARD_CODE, BN_FILL_BIRTHDAY, BN_FILL_URL
};
enum { BN_DOES_AUTO, BN_DOES_SEND, BN_DOES_SEND_AND_LEAVE, BN_DOES_BREAK };
/* What a host tells of a field: BN_EV_CARET, BN_EV_COMPOSING, BN_EV_TYPING, BN_EV_PASTED, and the last keeps it from
 * putting in what is pasted. */
enum { BN_TELLS_CARET = 1, BN_TELLS_COMPOSING = 2, BN_TELLS_TYPING = 4, BN_TELLS_PASTE = 8, BN_HOLDS_PASTE = 16 };
typedef struct {
    uint8_t keyboard, capitals;
    uint8_t correct, spelling; /* 0 as the system does, 1 no, 2 yes */
    uint8_t label;             /* of the return key */
    uint8_t look;              /* of the keyboard: 0 the system's, 1 light, 2 dark */
    uint8_t autofill, on_return;
    uint32_t caret, selection; /* colors, 0 for the system's */
    uint8_t hide_caret, select_on_focus, secret;
    uint32_t tells;            /* BN_TELLS_* */
    double paste_most;         /* do not read pasted files with more bytes, 0 for no limit */
} BnTyping;
static inline BnTyping bn_typing(BnIn *in) {
    BnTyping t;
    t.keyboard = bn_u8(in); t.capitals = bn_u8(in); t.correct = bn_u8(in); t.spelling = bn_u8(in); t.label = bn_u8(in); t.look = bn_u8(in);
    t.autofill = bn_u8(in); t.on_return = bn_u8(in); t.caret = bn_u32(in); t.selection = bn_u32(in);
    uint8_t f = bn_u8(in);
    t.hide_caret = (f & 1) != 0; t.select_on_focus = (f & 2) != 0; t.secret = (f & 4) != 0;
    t.tells = bn_u32(in); t.paste_most = bn_f64(in);
    return t;
}

/* What assistive technologies are told: see `Access` in native/node.blood. */
typedef struct {
    uint8_t role;
    uint8_t checked, selected, expanded, pressed; /* 0 not set, 1 no, 2 yes, 3 mixed */
    uint8_t disabled, hidden, read_only, required, invalid, busy;
    uint8_t orientation;                    /* 0 not set, 1 horizontal, 2 vertical */
    BnStr label, hint, value;
    uint32_t level;                         /* 0 if it has none */
    uint32_t position, count;               /* from 1, 0 if the tree tells */
    uint8_t ranged;                         /* the three numbers mean something */
    double now, min, max;                   /* an end that is open is infinite */
    uint64_t described_by, controls, active; /* nodes, 0 for none; one may be made later in the same buffer */
    uint8_t skipped;                        /* left out itself, while what is inside it is read */
    uint8_t one;                            /* read as one: its label says it all, and what is in it is hidden */
    uint8_t live;                           /* 1: read when its text changes, 2: at once */
    uint8_t current;                        /* 1 yes, 2 page, 3 step, 4 location, 5 date, 6 time */
    uint8_t popup;                          /* a press opens 1 a menu, 2 a listbox, 3 a tree, 4 a grid, 5 a dialog */
    BnStr description, test_id;
    uint16_t n_actions;                     /* read each with bn_action from a copy of `actions` */
    BnIn actions;
    uint8_t has_text;                       /* it draws a text itself, which can be read letter by letter */
    BnStr text;                             /* the part of it that is told */
    uint64_t text_skipped;                  /* the characters before that part */
    uint64_t text_from, text_to;            /* the selection in bytes of the part, alike for a caret alone */
    BnRect text_caret;                      /* in the node */
    uint32_t n_lines;                       /* read each with bn_line from a copy of `lines` */
    BnIn lines;
    BnStr href;                             /* where it leads, for what shows that. On a page of the web such a node is a
                                             * real link; a press on it without a modifier is only told, as ever */
    BnStr html;                             /* the element it is on a page of the web, such as "article", or nothing. It
                                             * comes in the buffer that makes the node */
} BnAccess;
typedef struct { uint64_t from, to; BnRect box; } BnLine; /* bytes of the part, and where they are in the node */
static inline BnLine bn_line(BnIn *in) {
    BnLine l;
    l.from = bn_u64(in); l.to = bn_u64(in);
    l.box.x = bn_f32(in); l.box.y = bn_f32(in); l.box.w = bn_f32(in); l.box.h = bn_f32(in);
    return l;
}
typedef struct { BnStr name, label; } BnAction;
static inline BnAction bn_action(BnIn *in) {
    BnAction a;
    a.name = bn_str(in); a.label = bn_str(in);
    return a;
}
static inline BnAccess bn_access(BnIn *in) {
    BnAccess a;
    memset(&a, 0, sizeof a);
    a.role = bn_u8(in);
    uint32_t f = bn_u32(in);
    a.checked = bn_u8(in); a.selected = bn_u8(in); a.expanded = bn_u8(in); a.pressed = bn_u8(in);
    a.label = bn_str(in); a.hint = bn_str(in); a.value = bn_str(in);
    a.disabled = (f & 1) != 0; a.hidden = (f & 2) != 0; a.read_only = (f & 4) != 0;
    a.required = (f & 8) != 0; a.invalid = (f & 16) != 0; a.busy = (f & 32) != 0;
    a.orientation = f & 64 ? 1 : f & 128 ? 2 : 0;
    if (f & 256) a.level = bn_u32(in);
    if (f & 512) { a.position = bn_u32(in); a.count = bn_u32(in); }
    a.ranged = (f & 1024) != 0;
    if (a.ranged) { a.now = bn_f64(in); a.min = bn_end(in); a.max = bn_end(in); }
    if (f & 2048) { a.described_by = bn_u64(in); a.controls = bn_u64(in); a.active = bn_u64(in); }
    a.skipped = (f & 0x1000) != 0; a.one = (f & 0x2000) != 0;
    if (f & 0x4000) a.live = bn_u8(in);
    if (f & 0x8000) a.current = bn_u8(in);
    if (f & 0x10000) a.popup = bn_u8(in);
    if (f & 0x20000) a.description = bn_str(in);
    if (f & 0x40000) {
        a.n_actions = bn_u16(in);
        a.actions = *in;
        for (int i = 0; i < a.n_actions && !in->bad; i++) bn_action(in);
        if (in->bad) a.n_actions = 0;
    }
    if (f & 0x80000) a.test_id = bn_str(in);
    if (f & 0x100000) {
        a.has_text = 1;
        a.text = bn_str(in); a.text_skipped = bn_u64(in); a.text_from = bn_u64(in); a.text_to = bn_u64(in);
        a.text_caret.x = bn_f32(in); a.text_caret.y = bn_f32(in); a.text_caret.w = bn_f32(in); a.text_caret.h = bn_f32(in);
        a.n_lines = bn_u32(in);
        a.lines = *in;
        if ((size_t)(in->end - in->p) / 32 < a.n_lines) in->bad = 1;
        else bn_take(in, (size_t)a.n_lines * 32);
        if (in->bad) a.n_lines = 0;
    }
    if (f & 0x200000) a.href = bn_str(in);
    if (f & 0x400000) a.html = bn_str(in);
    return a;
}

/* What may stand behind the frame and the padding in BN_OP_FRAME: a view that is held in sight while the scrolling
 * view around it scrolls. A bit of `sides` for each side that says how far from that edge of the scrolling view it
 * stays: top, right, bottom, left. It goes no further than the content of its parent reaches, and only along what
 * scrolls. The top wins over the bottom, the left over the right. For hosts that say `can stick`: the core counts
 * on it there. */
typedef struct { uint8_t sides; float at[4]; } BnStick;
static inline BnStick bn_stick(BnIn *in) {
    BnStick s = {0, {0, 0, 0, 0}};
    if (!bn_more(in)) return s;
    s.sides = bn_u8(in);
    for (int i = 0; i < 4; i++) s.at[i] = bn_f32(in);
    return s;
}

/* Progress of a CSS cubic-bezier at time `t`, both from 0 to 1. The first can go past that on the way. */
static inline float bn_ease(const float e[4], float t) {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    float lo = 0, hi = 1, u = t;
    for (int i = 0; i < 24; i++) {
        float v = 1 - u, x = 3 * v * v * u * e[0] + 3 * v * u * u * e[2] + u * u * u;
        if (x < t) lo = u; else hi = u;
        u = (lo + hi) / 2;
    }
    float v = 1 - u, y = 3 * v * v * u * e[1] + 3 * v * u * u * e[3] + u * u * u;
    /* A curve may go past its ends, but not to where numbers lose their meaning. */
    return y < -20 ? -20 : y > 20 ? 20 : y;
}

static inline uint32_t bn_mix_color(uint32_t a, uint32_t b, float t) {
    /* A clear color takes the other's hue, so fading in does not pass through black. */
    if (!(a & 0xff)) a = b & 0xffffff00;
    if (!(b & 0xff)) b = a & 0xffffff00;
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        float x = (float)((a >> s) & 0xff), y = (float)((b >> s) & 0xff), v = x + (y - x) * t + 0.5f;
        /* Some curves go past their end for a while. */
        out |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << s;
    }
    return out;
}

/* Events, as bytes in the same encoding: u8 kind, u64 node, f64 time (ms), f64 a b c d, u32 mods,
 * u32 code, text. */
enum {
    BN_EV_NONE, BN_EV_PRESS, BN_EV_CONTEXT, BN_EV_HOVER, BN_EV_ACTIVE, BN_EV_FOCUS, BN_EV_KEY, BN_EV_POINTER,
    BN_EV_WHEEL, BN_EV_TEXT, BN_EV_SELECT, BN_EV_SUBMIT, BN_EV_NUMBER, BN_EV_TOGGLE, BN_EV_SCROLL,
    BN_EV_DRAG_OVER, BN_EV_DROP_FILES, BN_EV_DROP_TEXT, BN_EV_DISMISS, BN_EV_ENV, BN_EV_FRAME, BN_EV_CLOSE,
    BN_EV_KEY_TEXT, /* `text` was typed into a node with BN_WANTS_TEXT */
    BN_EV_LINK,     /* a press on the part of a text with the address in `text` */
    /* The user's language, as text such as "de-AT". */
    BN_EV_LOCALE,
    BN_EV_COMPOSE,  /* what an input method composes in a node with BN_WANTS_TEXT; a b are the part it works on, in bytes */
    BN_EV_PASTE,    /* the clipboard's text, after BN_OP_PASTE or the platform's own way to paste */
    BN_EV_LOADED,   /* a: the picture of a node with BN_WANTS_LOAD can be shown, or 0 if it cannot be read */
    BN_EV_FACTS,    /* `text` is a name, its value, a name and so on, with \x1f between them: see below */
    BN_EV_BACK,     /* the system's back. code: BN_BACK_*, a: how far it is, 0 to 1, b: from the 1 left or 2 right edge */
    BN_EV_REOPEN,   /* the user opened the app again while it runs */
    BN_EV_ACTION,   /* the action called `text` of a node, chosen by the user of a screen reader */
    BN_EV_OFFER,    /* what is dragged over a node with BN_WANTS_DROP, at a b in it. `text`: see BN_GOODS_* */
    BN_EV_DROP,     /* that was let go there, in the same form. It stands for both events above that drop something */
    BN_EV_PINCH,    /* code BN_PINCH_*, a: how many times larger than at the start, b: degrees turned since, with the clock,
                     * c d: the place in the node, `text` that in the window. For a node with BN_WANTS_PINCH */
    BN_EV_SCROLLING, /* code BN_SCROLL_*, a b: how far past its edge, below 0 past the left and the top, c d: points a second */
    BN_EV_PASTED,   /* all that was pasted, in the form of BN_EV_DROP */
    BN_EV_CARET,    /* a b c d: where the caret of a field stands in it */
    BN_EV_COMPOSING, /* what an input method composes in a field, or nothing at its end */
    BN_EV_TYPING,   /* a key goes to a field, also of a keyboard on the screen: what it types, or its name, such as Backspace */
    BN_EV_MENU_ITEM, /* an own item of the menu of a text: its name, \x1f and the text that is selected */
    BN_EV_ZOOMED, /* a: how many times its size a scrolling node shows its content */
    BN_EV_CARRIED,  /* the drag of a node with BN_OP_CARRY is over; a: something took what it carried */
    BN_EV_TOLD,     /* a node of BN_KIND_NATIVE tells something: `text` is what BnTell wrote */
    BN_EV_OWN_SIZE, /* a b: how large such a node is by itself */
    BN_EV_LEAVES,   /* Tab goes on from such a node, or back from it if a is not 0 */
    BN_EV_PICTURE,  /* how the picture of a node with BN_WANTS_LOAD stands. a 0: b bytes of c are there, c 0 if nobody knows how
                     * many there are; a 1: it shows, b by c pixels large; a 2: it cannot be read, `text` says why */
    BN_EV_FONT,     /* a font of BN_OP_KEEP_FONT: its name, \x1f and why it cannot be used. a: it can */
    BN_EV_SNAPSHOT  /* a 1: `text` is a data: URL of the PNG that BN_OP_SNAPSHOT asked for; a 0: why there is none */
};
enum { BN_PINCH_START, BN_PINCH_MOVE, BN_PINCH_END, BN_PINCH_CANCEL };
enum { BN_SCROLL_REST, BN_SCROLL_DRAG, BN_SCROLL_GLIDE };
/* What is dropped or pasted comes as a text of parts with \x1e between them. The first letter of each says what it is. Files
 * go first: a file behind another part is not taken for one, as a text that another program made may hold anything. Leave
 * \x1e and \x1f out of such texts and addresses, and a file out whose name has one. */
enum {
    BN_GOODS_TEXT = 't', BN_GOODS_HTML = 'h', BN_GOODS_LINK = 'l',
    BN_GOODS_KIND = 'k', /* a kind that is there, as a MIME type: often all that is known during a drag */
    /* A file: its name, path, MIME type, bytes, an address if it has no path, and as letters what else there is to say: t if the
     * host made it for this, b if it is larger than the node wants and was not read. \x1f between them; what
     * is not known is empty, and the end may be left out. */
    BN_GOODS_FILE = 'f'
};
/* The code of BN_EV_POINTER is a phase, the button << 8, what points << 16, and the buttons that are down << 24, as bits.
 * a b: the place in the node, c: clicks, d: a number that tells the fingers apart, 0 for the mouse. `text`: the place in the window, how
 * hard it is pressed from 0 to 1, and how far a pen leans to the right and towards the user, in degrees. */
enum { BN_POINTER_DOWN, BN_POINTER_MOVE, BN_POINTER_UP, BN_POINTER_CANCEL, BN_POINTER_HOVER };
enum { BN_POINTS_MOUSE, BN_POINTS_TOUCH, BN_POINTS_PEN, BN_POINTS_ERASER };
/* A gesture starts, moves, and is cancelled or committed. A button only commits. */
enum { BN_BACK_START, BN_BACK_MOVE, BN_BACK_CANCEL, BN_BACK_COMMIT };
/* The code of BN_EV_CLOSE: the user closed the window, quits the app, logs out or shuts down, or
 * another program ends it. The app may turn it down: see BN_OP_ANSWER. a: 1 if the system only asks and nothing ends
 * yet, as before a logout that the user has still to confirm. An app that has something against it answers then, and one
 * that has not goes on without an answer: it has none by the time it waits for the next event. a: 2 if the app is over
 * whatever it says. It is told that it quits, not asked. */
enum { BN_CLOSE_WINDOW, BN_CLOSE_QUIT, BN_CLOSE_LOGOUT, BN_CLOSE_TERMINATE };
/* BN_EV_FACTS says what surrounds the app besides the window. Send all that the host knows once,
 * before or behind the first BN_EV_ENV, and later what changed. A name that is never sent leaves the app
 * with what `Env` in native/surroundings.blood starts with; one that the core does not know is skipped.
 *   text_scale     what the user set for texts: 1.3. The core makes them larger, so draw the sizes given
 *   accent         the color chosen for what stands out, as 8 hexadecimal digits, or nothing
 *   last_input     touch or pointer, before BN_EV_ACTIVE and BN_EV_PRESS come of the other of them: a finger on a computer
 *                  with a mouse, a mouse on a tablet. A host that never says it is taken at BN_ENV_TOUCH
 *   screen_reader  0 or 1, as all that is a yes or no
 *   background     nothing of the app can be seen
 *   woke           the computer woke up; the value says nothing
 *   network        of: none wifi cellular wired other, expensive constrained cellular-off, with spaces
 *   device         desktop, phone, tablet, tv, terminal
 *   version        of the system: 15.2.1
 *   width_class    compact, regular or nothing, where the system says so itself; the same for height_class
 *   can            what the platform can do, with spaces: hide restart haptics app-settings announce
 *                  windows tray back stick language
 *   clock          milliseconds since 1970 in UTC, a space, and how many minutes the user is ahead of UTC.
 *                  At the start, after sleep, and when the user changes the clock or travels
 *   languages      what the user reads, the best first: de-AT,en
 *   formats        whose dates and numbers the user wants, if that is not the first language: de-CH
 *   separators     the mark before the decimals and the one between thousands, if they are not those of the
 *                  above: ".'", or "," for none between thousands. Nothing if the user set none
 *   time_zone      Europe/Vienna
 *   hours          12 or 24, if the user set it; nothing if the language says
 *   first_weekday  mon, tue ... in the same way
 *   units          metric, us, uk
 *   temperature    celsius, fahrenheit
 *   short_date     how the user writes one, where the system has a setting for it: dd.MM.yy
 *   texts          texts of the app that are newer than its own, as {"de":{"hello":"Hallo"}}: during development, the
 *                  content of the file that the variable BLOOD_NATIVE_TEXTS names, at the start and when it changes
 *   reserved       areas inside the window that the device keeps, with ; between them: "fold 0 400 800 20"
 *                  or "covered" with x, y, width and height in points */
/* BN_EV_KEY: `text` is the key as the web names it, what it types, its place on the keyboard
 * ("KeyA", as KeyboardEvent.code) and what it types without modifiers, with \x1f between them. The
 * last two may be left out. a: it went down, b: again, because it is held, c: 1 while an input method composes with it, plus 2
 * if it came up because the window lost the keyboard, plus 4 if it waits for BN_OP_PASS_KEY. The time is that of the key.
 * BN_EV_PRESS: a: clicks, b c: the place in the node, d: 1 + the number of the finger that pressed, or 0. `text`: the place in the
 * window. Nothing but `a` for a press by a key.
 * BN_EV_WHEEL: a b: the steps or points, c: they are points. `text`: the place in the node and in the window.
 * BN_EV_DROP_FILES and BN_EV_DROP_TEXT: a b are the place in the node. */
/* For tests, besides these: an input method shows this text, which is not part of the field yet. */
enum { BN_PROBE_COMPOSE = 100 };
/* In BN_EV_ENV: a b c are the width, the height and the scale, d goes up when the system's fonts
 * changed and all text has to be measured anew, `mods` holds these bits, `code` the system, and
 * `text` numbers with \x1f between them, or nothing: the safe area (top, right, bottom, left,
 * keyboard on screen), and then, if the system's own buttons lie over the content, the height of
 * their bar and how far they reach in from the left and from the right, and then how many milliseconds the keyboard
 * on the screen takes to come or go, and the four numbers of its curve. BN_ENV_BARE says that the
 * system draws no title bar. With BN_ENV_CORE_KEYS the host sends every Tab as a key and moves neither
 * the focus nor what scrolls by itself: the core does. */
enum { BN_ENV_DARK = 1, BN_ENV_LESS_MOTION = 2, BN_ENV_CONTRAST = 4, BN_ENV_RTL = 8, BN_ENV_ACTIVE = 16, BN_ENV_TOUCH = 32, BN_ENV_APPLE = 64, BN_ENV_CORE_KEYS = 128,
    BN_ENV_MAXIMIZED = 256, BN_ENV_FULLSCREEN = 512, BN_ENV_BARE = 1024, BN_ENV_MINIMIZED = 2048 };
enum { BN_OS_LINUX, BN_OS_MACOS, BN_OS_WINDOWS, BN_OS_IOS, BN_OS_ANDROID, BN_OS_WEB };
#define BN_EVENT_HEAD (1 + 8 + 8 * 5 + 4 * 3)

/* What a host has to draw of BnRare, field by field. All of it can be left out: the box then looks plainer, and the rest of
 * the look has what comes nearest. A look says all there is each time, so what it leaves out is gone.
 *
 * - `filters`, over the box and all in it, the first one first, as CSS `filter`. The blurs among them are in `blur` of the look
 *   as well, for hosts that draw nothing else; with `filters` that one does not count.
 * - `backdrop`: the same over what is already drawn behind the box, inside of its corners or shape.
 * - `blend`: how the box, once drawn, goes onto what is behind it, as CSS `mix-blend-mode`.
 * - `shape`: everything the box draws, with what is in it, is cut to a rounded rectangle or a polygon. The core has seen to it
 *   that nothing outside of it is pressed.
 * - `mask`: the box and all in it are drawn as far as this gradient over the box is opaque.
 * - `bg_in_text`: the background and the gradients of a text are seen only through its letters, `background-clip: text`. The
 *   letters themselves are drawn in the color they have, which is mostly clear.
 * - `smooth`: corners as of iOS icons (`cornerCurve = .continuous`).
 * - `steps`: the whole transform, now also around the other axes. `transform` of the look gives way to them, but for its origin.
 * - `perspective`: how far the eye is from what is in this box, for the steps of the boxes right in it. It looks at
 *   the middle of this box.
 * - `back_hidden`: nothing of the box is drawn while it is turned away.
 * - `presses`: the core knows who gets a press. It is for hosts whose views get them by themselves.
 * - `timings`: the times of the look, each for some groups. The last one with a group counts, and the look's own comes
 *   before all of them.
 * - `keyframes`: goes on by itself for `ms` each time, after a delay, so many times or for ever: a turn; growing to
 *   twice the size while it fades to nothing, in the first three quarters; to half the opacity and back; or up by a
 *   quarter of its height and back. Not with BN_ENV_LESS_MOTION: the box stands as it is.
 * - `accent`: the color of the system's own control in a node of BN_KIND_CONTROL. It is set on the control itself, also
 *   if a box around it said it.
 *
 * And of BnMore, which belongs to single platforms:
 *
 * - `cursor`: the one for a single edge, a copy, a menu and so on, where the system has it.
 * - `glass`: iOS 26 and macOS 26, UIGlassEffect and NSGlassEffectView: clear or regular, following fingers if
 *   `glass_interactive`, with a tint. Where there is none, the background says enough.
 * - `material`: a system material of Apple's. Elsewhere a blurred backdrop comes near it.
 * - `mac`: NSVisualEffectView with this material, of what is behind the window or only behind the box, looking as
 *   in the window that is used always, never, or if it is that window.
 * - `ripple`, `elevation`: Android's wave from where a finger is, and its shadow. Elsewhere nothing.
 * - `blur_behind_window`: Windows 11 blurs what is behind a transparent window.
 */

/* What a host has to draw of bn_text_more and bn_letters, field by field. What it leaves out changes only how the
 * text looks, but it has to measure (native_measure) what it draws: `indent`, `runs`, `raise`, features, axes, `lang` and
 * `bg_pad_x` can make a text wider or higher.
 *
 * - Of `cut` only BN_CUT_CLIP comes for a text that is cut: no ellipsis. The core cuts at the start and in the middle by itself,
 *   and the host sees a text with an ellipsis in it. It also makes letters smaller until they fit, keeps words from standing
 *   alone on the last line, and puts a text lower in its box: a host sees another size or another padding, and `at` and
 *   `pretty` are 0. BnTextMore has them for texts that are measured or drawn without a scene.
 * - `indent`: the first line starts this far from where the others do. `runs`: which way it runs and where it starts,
 *   in place of what its first letter says.
 * - `selection`: behind the selected letters. The letters keep their color. `caret`: of a field.
 * - `line_*`: underlines and strikes, as CSS `text-decoration-*` and `text-underline-offset`.
 * - `shadows`: drawn behind the letters, the last one first.
 * - `raise`: as CSS `vertical-align`. SUB and SUPER as the font has it, or a fifth of the size down and a third up. TOP and
 *   BOTTOM: with the top or the bottom of the letters around it; MIDDLE: its middle half an x above the baseline;
 *   POINTS and SHARE as they say. The letters are as large as their size says in any case.
 * - `clear`: the letters are not drawn. Their color is nearly clear, too, for hosts that do not know this.
 * - `lang`: which forms of letters the font takes, where lines may break, and the voice of a screen reader.
 * - `bg_*`: `bg` of a span is as high as its font, on each line a box of its own with these corners. `bg_pad_x` is room
 *   within the line at the two ends of the span, which `bg` fills; `bg_pad_y` makes only `bg` higher.
 * - `copies`: a copy of selected text has this in place of the span, if any letter of it is selected. The core uses it
 *   for the ellipsis of a text that it cut itself, and for hidden words.
 * - `antialiased`: macOS only: thinner letters, without the thickening of light text.
 *
 * Links: a node with links has BN_WANTS_TOUCH and BN_WANTS_HOVER if they look different under the pointer, and the core finds out
 * which one that is. On hosts with BN_ENV_CORE_KEYS it can have the focus, and the core has Tab and Enter. The press on
 * a link is BN_EV_LINK as ever. */

/* ---- what moves, for hosts that define BN_KNOWS_MOTION before they include this file ---- */

/* What of a view a track moves. Lengths are in points of the window, angles in degrees. */
enum {
    BN_PROP_OPACITY, BN_PROP_X, BN_PROP_Y, BN_PROP_ROTATE, BN_PROP_ROTATE_X, BN_PROP_ROTATE_Y, BN_PROP_SCALE,
    BN_PROP_SCALE_X, BN_PROP_SCALE_Y, BN_PROP_BACKGROUND, BN_PROP_BORDER_COLOR, BN_PROP_COLOR, BN_PROP_RADIUS_TL,
    BN_PROP_RADIUS_TR, BN_PROP_RADIUS_BR, BN_PROP_RADIUS_BL, BN_PROP_LEFT, BN_PROP_TOP, BN_PROP_WIDTH,
    BN_PROP_HEIGHT, BN_PROP_STICKY_TOP, BN_PROP_STICKY_LEFT,
    BN_PROP_ATTR /* the attribute `name` of a node of BN_KIND_NATIVE */
};
enum { BN_SCROLLED_X, BN_SCROLLED_Y, BN_PULLED_X, BN_PULLED_Y };

#ifdef BN_KNOWS_MOTION
#include <math.h>

/* One stop of a curve: where it is at a time, or for so many points scrolled. A color has `color`. */
typedef struct { float at, value; uint32_t color; } BnMoveStop;
/* One property of a node over time (BN_OP_ANIMATE), or as a view is scrolled (BN_OP_DRIVE). */
typedef struct {
    uint8_t slot, prop;     /* with the name they tell tracks of a node apart: a new one takes the place of the same */
    char *name;             /* of an attribute, or "" */
    uint8_t follows;        /* it goes by the scrolling, not by the time */
    float fps;              /* it needs no more pictures a second than this. 0: as many as there are */
    uint8_t repeats;        /* after the last stop it goes on at the time `again` */
    float again;
    uint8_t colored;
    int n;                  /* without stops the track is taken away */
    BnMoveStop *stops;      /* by time in milliseconds, or by points. Straight lines lead from one to the next */
    /* Of one that follows: */
    uint64_t of;            /* the scrolling node */
    uint8_t what;           /* BN_SCROLLED_X and so on */
    uint8_t within;         /* `held` follows the changes of what is scrolled, but stays between lo and hi, and stands for it */
    float lo, hi, held;
    float before, behind;   /* past the first and the last stop it goes on by so much for each point */
    int n_colors;           /* if there are any, what came out is looked up in these, by `at` */
    BnMoveStop *colors;
    /* For whoever plays it: */
    double since;           /* when it was first shown, below 0 if it was not yet */
    double last;            /* what was scrolled then, for `within` */
    uint8_t met;
} BnTrack;

static inline BnMoveStop *bn_move_stops(BnIn *in, int n, int colored) {
    size_t left = (size_t)(in->end - in->p) / 8;
    if ((size_t)n > left) { in->bad = 1; return NULL; }
    BnMoveStop *s = n ? calloc((size_t)n, sizeof *s) : NULL;
    if (n && !s) { in->bad = 1; return NULL; }
    for (int i = 0; i < n; i++) {
        s[i].at = bn_f32(in);
        if (colored) s[i].color = bn_u32(in);
        else s[i].value = bn_f32(in);
    }
    return s;
}
static inline void bn_track_free(BnTrack *t) {
    free(t->name); free(t->stops); free(t->colors);
    memset(t, 0, sizeof *t);
}
/* Reads what follows the node in BN_OP_ANIMATE and BN_OP_DRIVE. Free it with bn_track_free, unless it goes to bn_tracks_put. */
static inline BnTrack bn_track(BnIn *in, uint8_t code) {
    BnTrack t = {0};
    t.since = -1;
    t.slot = bn_u8(in); t.prop = bn_u8(in);
    BnStr name = t.prop == BN_PROP_ATTR ? bn_str(in) : (BnStr){"", 0};
    t.name = calloc(1, (size_t)name.len + 1);
    if (t.name) memcpy(t.name, name.p, name.len);
    if (code == BN_OP_ANIMATE) {
        t.fps = bn_f32(in); t.repeats = bn_u8(in); t.again = bn_f32(in);
        t.colored = bn_u8(in); t.n = bn_u16(in);
        t.stops = bn_move_stops(in, t.n, t.colored);
    } else {
        t.follows = 1;
        t.of = bn_u64(in); t.what = bn_u8(in);
        t.within = bn_u8(in); t.lo = bn_f32(in); t.hi = bn_f32(in); t.held = bn_f32(in);
        t.n = bn_u16(in);
        t.stops = bn_move_stops(in, t.n, 0);
        t.before = bn_f32(in); t.behind = bn_f32(in);
        t.n_colors = bn_u16(in);
        t.colored = t.n_colors > 0;
        t.colors = bn_move_stops(in, t.n_colors, 1);
    }
    if (in->bad || !t.name) { in->bad = 1; bn_track_free(&t); }
    return t;
}

/* Where stops are at `x`. Of two at one place the later counts from there on. */
static inline double bn_stops_at(const BnMoveStop *s, int n, double x, uint32_t *color) {
    int lo = 0, hi = n; /* how many stops are not behind x */
    while (lo < hi) { int mid = (lo + hi) / 2; if (s[mid].at <= x) lo = mid + 1; else hi = mid; }
    const BnMoveStop *a = &s[lo > 0 ? lo - 1 : 0], *b = &s[lo < n ? lo : n - 1];
    double p = b->at > a->at && x > a->at ? (x - a->at) / (b->at - a->at) : 0;
    if (color) *color = bn_mix_color(a->color, b->color, (float)p);
    return a->value + (b->value - a->value) * p;
}

/* How far the node `of` is scrolled: `what` is BN_SCROLLED_X and so on, pulled counts from 0 up. */
typedef double (*BnScrolledBy)(void *data, uint64_t of, uint8_t what);

/* What a track shows at `now` in milliseconds, on a clock of the host's that only goes forward. A color comes in `color`.
 * `moving` gets 1 if it will show something else later without anybody scrolling. */
static inline double bn_track_at(BnTrack *t, double now, BnScrolledBy by, void *data, uint32_t *color, int *moving) {
    if (!t->n) return 0;
    if (t->follows) {
        double x = by ? by(data, t->of, t->what) : 0;
        if (t->within) {
            if (t->met) {
                double next = t->held + (x - t->last);
                t->held = (float)(next < t->lo ? t->lo : next > t->hi ? t->hi : next);
            }
            t->met = 1;
            t->last = x;
            x = t->held;
        }
        const BnMoveStop *first = t->stops, *last = &t->stops[t->n - 1];
        double y = x < first->at ? first->value + (x - first->at) * t->before
            : x > last->at ? last->value + (x - last->at) * t->behind : bn_stops_at(t->stops, t->n, x, NULL);
        if (t->n_colors) bn_stops_at(t->colors, t->n_colors, y, color);
        return y;
    }
    if (t->since < 0) t->since = now;
    double ms = now - t->since, end = t->stops[t->n - 1].at;
    if (t->repeats && end > t->again) {
        if (ms > end) ms = t->again + fmod(ms - end, end - t->again);
        *moving = 1;
    } else if (ms < end) *moving = 1;
    return bn_stops_at(t->stops, t->n, ms, t->colored ? color : NULL);
}

/* The tracks of one node. Begin with zeros. */
typedef struct { BnTrack *all; int n, room; } BnTracks;

static inline void bn_tracks_clear(BnTracks *s) {
    for (int i = 0; i < s->n; i++) bn_track_free(&s->all[i]);
    free(s->all);
    memset(s, 0, sizeof *s);
}
/* Takes a track in, in place of the one for the same, and gives it a time when it is first shown. One without stops only takes the
 * other away. For one that follows, ask bn_tracks_at right after, so that it knows where what it follows is. */
static inline void bn_tracks_put(BnTracks *s, BnTrack t) {
    int i = 0;
    while (i < s->n && !(s->all[i].slot == t.slot && s->all[i].prop == t.prop && strcmp(s->all[i].name, t.name ? t.name : "") == 0)) i++;
    if (i < s->n) {
        bn_track_free(&s->all[i]);
        s->all[i] = s->all[--s->n];
    }
    if (!t.n) { bn_track_free(&t); return; }
    if (s->n == s->room) {
        int room = s->room ? s->room * 2 : 4;
        BnTrack *all = realloc(s->all, (size_t)room * sizeof *all);
        if (!all) { bn_track_free(&t); return; }
        s->all = all;
        s->room = room;
    }
    s->all[s->n++] = t;
}

/* What the tracks of a node say together. `has` has a bit (1 << BN_PROP_*) for what they say anything about: all else stays as the
 * node has it. Opacity and scales multiply with those of the look, x, y and the angles are added to its transform, and the rest
 * takes the place of what the look, the frame, bn_stick and the texts have. */
typedef struct {
    uint32_t has;
    float opacity, x, y, rotate, rotate_x, rotate_y, scale_x, scale_y;
    uint32_t background, border, color;
    float radius[4];
    float left, top, width, height, sticky_top, sticky_left;
    float fps;    /* the most pictures a second that what moves needs, 0 for as many as there are */
} BnMoved;

/* Works out all tracks but those of attributes, for which there is bn_track_at. Returns whether another frame is needed. */
static inline int bn_tracks_at(BnTracks *s, double now, BnScrolledBy by, void *data, BnMoved *m) {
    int moving = 0, all = 0;
    float fps = 0;
    uint8_t slot[BN_PROP_ATTR] = {0};
    memset(m, 0, sizeof *m);
    m->opacity = m->scale_x = m->scale_y = 1;
    for (int i = 0; i < s->n; i++) {
        BnTrack *t = &s->all[i];
        uint32_t c = 0;
        int goes = 0;
        double exact = bn_track_at(t, now, by, data, &c, &goes);
        float v = (float)exact;
        if (goes) {
            moving = 1;
            if (t->fps <= 0) all = 1;
            else if (t->fps > fps) fps = t->fps;
        }
        if (t->prop >= BN_PROP_ATTR) continue;
        /* Where one stands in for another, the higher slot wins. */
        int first = !(m->has >> t->prop & 1);
        int wins = first || t->slot >= slot[t->prop];
        m->has |= 1u << t->prop;
        if (wins) slot[t->prop] = t->slot;
        switch (t->prop) {
        case BN_PROP_OPACITY: m->opacity *= v < 0 ? 0 : v > 1 ? 1 : v; break;
        case BN_PROP_X: m->x += v; break;
        case BN_PROP_Y: m->y += v; break;
        case BN_PROP_ROTATE: m->rotate += v; break;
        case BN_PROP_ROTATE_X: m->rotate_x += v; break;
        case BN_PROP_ROTATE_Y: m->rotate_y += v; break;
        case BN_PROP_SCALE: m->scale_x *= v; m->scale_y *= v; break;
        case BN_PROP_SCALE_X: m->scale_x *= v; break;
        case BN_PROP_SCALE_Y: m->scale_y *= v; break;
        case BN_PROP_BACKGROUND: if (wins) m->background = c; break;
        case BN_PROP_BORDER_COLOR: if (wins) m->border = c; break;
        case BN_PROP_COLOR: if (wins) m->color = c; break;
        case BN_PROP_RADIUS_TL: case BN_PROP_RADIUS_TR: case BN_PROP_RADIUS_BR: case BN_PROP_RADIUS_BL:
            if (wins) m->radius[t->prop - BN_PROP_RADIUS_TL] = v < 0 ? 0 : v;
            break;
        case BN_PROP_LEFT: if (wins) m->left = v; break;
        case BN_PROP_TOP: if (wins) m->top = v; break;
        case BN_PROP_WIDTH: if (wins) m->width = v < 0 ? 0 : v; break;
        case BN_PROP_HEIGHT: if (wins) m->height = v < 0 ? 0 : v; break;
        case BN_PROP_STICKY_TOP: if (wins) m->sticky_top = v; break;
        case BN_PROP_STICKY_LEFT: if (wins) m->sticky_left = v; break;
        }
    }
    m->fps = all ? 0 : fps;
    return moving;
}
#endif

/* What a host has to do about fingers, fields and drops. Everything here is new in version 4 and can be left out: what is missing
 * then does nothing, and says nothing wrong.
 *
 * - Fingers. The innermost node with BN_WANTS_POINTER hears of each finger that goes down in it, with its
 *   number, until that is lifted, wherever it goes: down, every move, up, or cancelled if the system takes it.
 *   So it does of a mouse, also without a button (BN_POINTER_HOVER), and of its buttons at the side, 3 and 4,
 *   which go to the window's own node (1) if nothing else wants them. The core makes drags, pinches, long presses
 *   and clicks with the other buttons of it, so tell it when any button goes down and up.
 * - A finger in a scroll view holds BN_EV_ACTIVE back for 130 ms, or until it is lifted, and sends none if it scrolls: rows
 *   do not flash then. The core keeps the look of a short tap long enough to be seen.
 * - Such a node with BN_OP_TOUCH and without `for_good` shares its fingers: presses, scroll views and the menu
 *   work as if it were not there, but a finger that goes one of its `ways` must not scroll anything yet.
 *   BN_OP_FINGER follows as soon as it is clear whose it is. With 0 it may scroll, from where it is by then.
 *   With a node all else that the finger did is over: no press, no scrolling, no menu; send BN_EV_ACTIVE and
 *   BN_EV_SCROLLING for what ended, and go on with BN_EV_POINTER. Both can come more than once for a finger.
 * - `leaves`: such a finger is the node's, too, until it has gone one of these ways and something around the node can
 *   scroll with it. Then the node hears BN_POINTER_CANCEL. A mouse stays with the node.
 * - `slop`: the node takes fingers and presses there, too, unless something in front does. What clips it clips that.
 * - `finds` when looking for what is under the pointer.
 * - BN_WANTS_PINCH: BN_EV_PINCH for the gesture of a touchpad, and the wheel with Ctrl held as BN_EV_WHEEL.
 * - The menu of a node (BN_EV_CONTEXT) by holding a finger down: not where a node inside of it has `long_ms`.
 * - BN_WANTS_SCROLL_STATE: BN_EV_SCROLLING when that changes, while something is pulled past its edge with each
 *   step.
 * - Scrolling as `BnScroll` says. A node with a `zoom_max` that is not 1 zooms by itself, with two fingers, a
 *   touchpad, Ctrl and the wheel, and tells it with BN_EV_ZOOMED, then BN_EV_SCROLL: its offset counts in
 *   points as they are shown.
 * - BN_EV_OFFER whenever something is dragged over another node or place, with what the system tells before it
 *   is let go. It may be let go if BN_OP_TAKE_DROP says so, and until that comes if the node has BN_WANTS_DROP.
 *   Then BN_EV_DROP. A picture that is in no file goes into one of the host's own, with BN_GOODS_FILE and `t`.
 * - BN_OP_TYPING for the keyboard, what the system fills in and how return works: with BN_DOES_SEND it sends
 *   BN_EV_SUBMIT also in a field of several lines, where Shift or Alt with it break the line.
 *   BN_DOES_SEND_AND_LEAVE is BN_DOES_SEND: the core takes the focus away.
 * - BN_OP_TAKE_KEYS: hold these back from the field that has the focus, or its input method, and send them as
 *   BN_EV_KEY with c: 4. BN_OP_PASS_KEY answers each: with 1 the field gets it after all. Never hold back what
 *   is typed into a field with `secret`, and nothing while an input method composes: the keys are its own then.
 *   The names are those of BN_EV_KEY. A letter means the key that types it, or, where the layout has none, the
 *   one at its place on a US keyboard: "c" with Ctrl is Ctrl and the Cyrillic letter there.
 * - BN_OP_TYPE_INTO: while no field has the focus, and input methods are off for that, give the focus to this
 *   one as soon as an input method begins to compose. Letters come by BN_OP_INSERT without that.
 * - BN_EV_KEY also when a key comes up, and for all that are down with c: 2 when the window loses the keyboard.
 * - `text` and `lines` of BN_OP_ACCESS, for a screen reader that goes through a text by letter, word and line.
 *
 * What a host has to do for version 4, besides reading operations with bn_next_op:
 *
 * - Send BN_EV_FACTS: whatever of it the platform knows.
 * - A user who quits the app, a logout and SIGTERM come as BN_EV_CLOSE with their code. The loop then
 *   ends, or BN_OP_ANSWER follows: hold the system off for BN_WAIT as long as it allows, tell it no
 *   for BN_STAY. On Linux and Windows the core takes Ctrl+Q for quitting if nothing else does.
 * - With `can hide`, carry out BN_OP_SHOW, and send BN_EV_REOPEN when the user opens the app again.
 * - With `can back`, send BN_EV_BACK, but only after BN_OP_BACK said that somebody wants it.
 * - Carry out the other commands from BN_OP_APPEARANCE on, where the platform has such a thing.
 * - Of BN_OP_ACCESS: skipped, live, current, popup, description, actions and test_id. One with an
 *   action called activate, longpress, increment, decrement, expand, collapse, escape or magicTap
 *   answers the system's own gesture for that. Send BN_EV_ACTION.
 * - Lengths are in points of the window, in both directions. An app that zooms its interface has all of
 *   them multiplied by the core before they get here.
 *
 * What came later without another version, since a host goes past what it does not know. A host that lacks some of it shows
 * the rest as before. The GTK host has all of it but BnMore, the blur of a picture, `bg_*` and `copies` of letters, and `href`
 * and `html` of BnAccess, which no host has yet:
 *
 * - BnRare, for hosts that define BN_KNOWS_RARE before they include this file: filters, what is behind a box, cuts,
 *   masks, turns in space, motion that goes on by itself and times of their own for some of what changes. BN_ANIMATE_FILTER and its like tell what eases of it.
 * - bn_text_more and BnLetters behind a text and a field: where lines are cut and stand, lines under letters,
 *   shadows, raised letters, features and axes of fonts, colors of the caret and of what is selected, and holes that
 *   other views lie in. A picture has its place and hard pixels.
 * - bn_stick behind a frame, for hosts that say `can stick`.
 * - `snap` of BnScroll, which only the iOS host follows: where the platform cannot say where a fling ends, base/scroll_area.blood
 *   scrolls on once it rests.
 * - Nodes of BN_KIND_NATIVE with BN_OP_ATTRS, BN_OP_TELL, BN_OP_FOCUS_INTO and BN_EV_TOLD, BN_EV_OWN_SIZE, BN_EV_LEAVES:
 *   bn_element.h says what to do and does most of it.
 * - BN_OP_CARRY and BN_EV_CARRIED, BN_OP_WINDOW with BN_ENV_BARE, and BN_OP_FONT, after which `d` of BN_EV_ENV
 *   goes up.
 * - `href` and `html` of BnAccess: see there. The first is for every host that can show or copy an address, the other
 *   for pages of the web.
 * - BN_OP_KEEP_PICTURE and BN_OP_DROP_PICTURE. They come before the nodes that show the picture. The address that
 *   nodes and drawings have for it is kept:NAME#NUMBER: another number is another picture, so a host looks for the name
 *   and leaves the number alone. The core knows how large it is. It may come new for every frame. It stays while the
 *   host's process does, also if the window or the activity is made anew.
 * - BN_EV_PICTURE for a node with BN_WANTS_LOAD, before BN_EV_LOADED where that is due too, and as it loads for what
 *   comes over the net. The size is the picture's own, turned upright.
 * - BN_OP_KEEP_FONT: also comes before the nodes. Several fonts with one name are the weights and slants of a family: take the
 *   nearest as CSS does. Measure texts anew then, and have `d` of BN_EV_ENV go up. Always answer, also for one that is
 *   there already.
 * - BN_OP_SNAPSHOT: a PNG of the node and what is in it, with nothing behind it, as it looks when the whole buffer has been
 *   applied and laid out. Always answer.
 * - BN_OP_LANGUAGE for hosts that say `can language`: texts start on that side from then on, and so do fields and
 *   whatever else goes by the direction of the window. Letters take the forms that they have in this language, and all texts
 *   are measured anew if that may change anything (`d` of BN_EV_ENV goes up). Screen readers and the
 *   system's own menus go by it, too. BN_ENV_RTL stays that of the system.
 *
 * - BN_OP_ANIMATE and BN_OP_DRIVE, for hosts that say `can motion` (no host does yet). Without it the core works out every frame
 *   itself and sends looks, frames and texts, so a host shows all of it anyway, but the app has to run for each. With it:
 *   - The look, the frame and the rest say how a node is without its tracks. Keep that, and put on top of it what BnMoved
 *     says, in each frame that is drawn. A new look or frame changes what is below and leaves the tracks alone. They go only when
 *     their node goes or one without stops comes.
 *   - What a track moves does not go by the times of the look as well: BN_ANIMATE_* never names it while there is one.
 *   - Time counts from the first frame that shows a track, not from when it came. After its last stop it holds.
 *   - Frames are needed while bn_tracks_at says so and the node can be seen. Behind another window, out of the page or while the
 *     window is hidden leave them out: the time goes on, so the next one shows the right place. BnMoved has how
 *     many a second are enough.
 *   - BN_OP_DRIVE in the same frame in which the scrolling is drawn, also while a list is swung by the system. The core hears of
 *     BN_EV_SCROLL as ever.
 *   - LEFT, TOP, WIDTH and HEIGHT are the box within its parent, as in BN_OP_FRAME: what is in it keeps its own place. With a
 *     size, a node with BnRare or a picture is drawn anew.
 *   - ROTATE_X and ROTATE_Y are turns behind those of BnRare, or, for a node without steps of its own, as if
 *     seen from far away: it only gets lower or narrower.
 *   - The host has nothing to do for less motion: the core sends no tracks then but those that an app wants anyway.
 *   - The host finds the node under a finger where it is drawn. The core counts a node as being where it is without its tracks.
 *
 * And what came with version 3:
 *
 * - BN_WANTS_TEXT: while such a node has the focus the system's input methods work in it. Send what
 *   they and the keyboard type as BN_EV_KEY_TEXT, what is composed as BN_EV_COMPOSE (an empty text at
 *   its end), and what they leave as BN_EV_KEY, Tab among it. BN_OP_TYPE_AT says where the caret is, for
 *   the window of the input method.
 * - BN_OP_PASTE: read the clipboard and answer with BN_EV_PASTE, also if it holds no text. A node with
 *   BN_WANTS_TEXT and BN_TELLS_PASTE gets BN_EV_PASTED before it, with the HTML and the files too, and
 *   with BN_HOLDS_PASTE only that.
 * - BN_WANTS_LOAD: send BN_EV_LOADED when a new picture can be shown or cannot be read, and when a
 *   node whose picture is there already comes to want it.
 * - The place of a drop in a and b.
 * - The place of a key and what it types without modifiers, for shortcuts.
 * - BN_ENV_MAXIMIZED and the like, where there are windows.
 * - Of what BN_OP_ACCESS says, whatever the system has a word for. An empty `value` takes back the one
 *   before. When assistive technology asks a node with `ranged` for more or less, send ArrowUp or
 *   ArrowDown to it as a key that goes down and comes up.
 * - Where there are windows: BN_WINDOW_DRAG is a title bar, with all that the system does there on a double
 *   click or the secondary button, but what can be pressed in it is pressed. BN_RESIZE_* sizes the
 *   window, under the system's cursor for that edge. BN_OP_RESTORE undoes minimized, maximized and full
 *   screen at once. If a loop of the system runs while the window is sized, bn_turn lets the app answer
 *   before the frame is painted.
 * - A press of the main button on an empty place takes the focus out of a field, see leave_field in
 *   gtk_input.c. For Escape desktop/run.blood sees to it.
 * - A link that is dropped comes as BN_EV_DROP_TEXT with its address.
 * - Start and end of a text go by the system's language (BN_ENV_RTL), or by BN_OP_LANGUAGE. The core has turned them round
 *   already where a part of the window is written the other way. */

#endif
