/* Decodes the change buffer that native/wire.blood writes. Hosts in C, C++ and Objective-C share
 * this file. All numbers are little-endian; text is UTF-8 and not NUL-terminated. A read past the
 * end gives zeros and sets `bad`, after which the host stops applying the buffer. */
#ifndef BLOOD_NATIVE_WIRE_H
#define BLOOD_NATIVE_WIRE_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Goes up only when something gets another meaning. What is new comes in operations of its own and
 * at the end of others, and every operation says how long it is: read them with bn_next_op. */
#define BN_WIRE_VERSION 4

typedef struct { const uint8_t *p, *end; int bad; } BnIn;
typedef struct { const char *p; uint32_t len; } BnStr;

enum { BN_KIND_VIEW, BN_KIND_TEXT, BN_KIND_IMAGE, BN_KIND_SCROLL, BN_KIND_INPUT, BN_KIND_CANVAS, BN_KIND_CONTROL };
enum { BN_BUTTON, BN_CHECKBOX, BN_SWITCH, BN_SLIDER, BN_PROGRESS, BN_SPINNER };
/* Changes to nodes, then commands. */
enum {
    BN_OP_END, BN_OP_CREATE, BN_OP_REMOVE, BN_OP_MOVE, BN_OP_FRAME, BN_OP_LOOK, BN_OP_CONTENT,
    BN_OP_WANTS, BN_OP_ACCESS, BN_OP_EXTENT,
    BN_OP_TOUCH,        /* u64 node, then bn_touch */
    BN_OP_TYPING,       /* u64 node, then bn_typing */
    BN_OP_MENU,         /* u64 node, u16 count, then bn_action for each: own items in the menu of its selected text */
    BN_OP_EFFECTS,      /* u64 node, then bn_effects: what of its look BN_OP_LOOK does not say */
    BN_OP_STICK,        /* u64 node, then bn_stick: it stays in sight while another node scrolls. Only with `can stick` */
    BN_OP_FOCUS = 20, BN_OP_BLUR, BN_OP_REVEAL, BN_OP_SCROLL_TO, BN_OP_SELECT, BN_OP_TITLE,
    BN_OP_COPY, BN_OP_OPEN_URL, BN_OP_RESIZE, BN_OP_MINIMIZE, BN_OP_MAXIMIZE, BN_OP_FULLSCREEN,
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
    BN_OP_PASS_KEY      /* u8: the first key that still waits (c: 4 in BN_EV_KEY) goes on to its field, or the app used it */
};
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
    /* From here on only in BnEffects: BnLook has the one before that is nearest. The first are for one edge or corner. */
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
    BN_BLEND_EXCLUSION, BN_BLEND_HUE, BN_BLEND_SATURATION, BN_BLEND_COLOR, BN_BLEND_LUMINOSITY
};
enum { BN_ALIGN_START, BN_ALIGN_CENTER, BN_ALIGN_END, BN_ALIGN_JUSTIFY };
enum { BN_LINE_SOLID, BN_LINE_DASHED, BN_LINE_DOTTED, BN_LINE_NONE };
enum { BN_FIT_CONTAIN, BN_FIT_COVER, BN_FIT_FILL, BN_FIT_NONE, BN_FIT_SCALE_DOWN };
enum { BN_ANIMATE_COLORS = 1, BN_ANIMATE_OPACITY = 2, BN_ANIMATE_TRANSFORM = 4, BN_ANIMATE_FRAME = 8, BN_ANIMATE_SHADOW = 16 };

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
} BnLook;

static inline void bn_look_free(BnLook *l) {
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

static inline void bn_gradient(BnIn *in, BnGradient *g) {
    g->kind = bn_u8(in); g->angle = bn_f32(in); g->x = bn_f32(in); g->y = bn_f32(in);
    g->repeating = bn_u8(in);
    g->stops = bn_stops(in, &g->n);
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
        for (; l.n_gradients < n && !in->bad; l.n_gradients++) bn_gradient(in, &l.gradients[l.n_gradients]);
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
        for (int i = 0; i < 4; i++) l.easing[i] = bn_f32(in);
    }
    return l;
}

/* What few boxes have besides a look, in BN_OP_EFFECTS. Everything here can be left out, and then the box looks plainer:
 * the end of this file says what each field asks for. */
enum { BN_FILTER_BLUR, BN_FILTER_BRIGHTNESS, BN_FILTER_CONTRAST, BN_FILTER_GRAYSCALE, BN_FILTER_HUE_ROTATE, BN_FILTER_INVERT,
    BN_FILTER_OPACITY, BN_FILTER_SATURATE, BN_FILTER_SEPIA, BN_FILTER_DROP_SHADOW };
/* `amount`: points of a blur, degrees of a turn of the hues, else a share: 1 is all of it, or as it was. */
typedef struct { uint8_t kind; float amount; BnShadow shadow; } BnFilter;
enum { BN_LOOK_BLEND_NORMAL, BN_LOOK_BLEND_MULTIPLY, BN_LOOK_BLEND_SCREEN, BN_LOOK_BLEND_OVERLAY, BN_LOOK_BLEND_DARKEN,
    BN_LOOK_BLEND_LIGHTEN, BN_LOOK_BLEND_COLOR_DODGE, BN_LOOK_BLEND_COLOR_BURN, BN_LOOK_BLEND_HARD_LIGHT, BN_LOOK_BLEND_SOFT_LIGHT,
    BN_LOOK_BLEND_DIFFERENCE, BN_LOOK_BLEND_EXCLUSION, BN_LOOK_BLEND_HUE, BN_LOOK_BLEND_SATURATION, BN_LOOK_BLEND_COLOR,
    BN_LOOK_BLEND_LUMINOSITY, BN_LOOK_BLEND_PLUS_DARKER, BN_LOOK_BLEND_PLUS_LIGHTER };
/* So many points and a share of the box: bn_offset. */
typedef struct { float px, share; } BnOffset;
typedef struct { BnOffset x, y; } BnSpot;
enum { BN_SHAPE_NONE, BN_SHAPE_INSET, BN_SHAPE_POLYGON };
enum { BN_MATERIAL_NONE, BN_MATERIAL_ULTRA_THIN, BN_MATERIAL_THIN, BN_MATERIAL_REGULAR, BN_MATERIAL_THICK, BN_MATERIAL_CHROME };
enum { BN_MAC_NONE, BN_MAC_TITLEBAR, BN_MAC_SELECTION, BN_MAC_MENU, BN_MAC_POPOVER, BN_MAC_SIDEBAR, BN_MAC_HEADER_VIEW, BN_MAC_SHEET,
    BN_MAC_WINDOW_BACKGROUND, BN_MAC_HUD_WINDOW, BN_MAC_FULL_SCREEN_UI, BN_MAC_TOOL_TIP, BN_MAC_CONTENT_BACKGROUND,
    BN_MAC_UNDER_WINDOW_BACKGROUND, BN_MAC_UNDER_PAGE_BACKGROUND };
enum { BN_MAC_ALWAYS, BN_MAC_WITH_WINDOW, BN_MAC_NEVER };
enum { BN_STEP_MOVE_X, BN_STEP_MOVE_Y, BN_STEP_SCALE, BN_STEP_SCALE_X, BN_STEP_SCALE_Y, BN_STEP_ROTATE, BN_STEP_ROTATE_X, BN_STEP_ROTATE_Y,
    BN_STEP_SKEW_X, BN_STEP_SKEW_Y, BN_STEP_PERSPECTIVE };
typedef struct { uint8_t kind; float amount; } BnStep; /* points, a factor, or degrees clockwise */
typedef struct { float ms, delay; uint32_t animate; /* BN_ANIMATE_* */ float easing[4]; } BnTransition;
enum { BN_KEYFRAMES_NONE, BN_KEYFRAMES_SPIN, BN_KEYFRAMES_PING, BN_KEYFRAMES_PULSE, BN_KEYFRAMES_BOUNCE };

typedef struct {
    uint16_t n_filters, n_backdrop, n_points, n_steps, n_transitions;
    BnFilter *filters, *backdrop;
    uint8_t blend; /* BN_LOOK_BLEND_* */
    uint8_t shape, even_odd; /* BN_SHAPE_* */
    BnOffset inset[4]; /* of an inset: top, right, bottom, left, */
    float inset_radius[4]; /* and its corners from the top left on */
    BnSpot *points; /* of a polygon */
    uint8_t masked;
    BnGradient mask;
    uint8_t glass, glass_clear, glass_interactive;
    uint32_t glass_tint; /* 0: none */
    uint8_t material; /* BN_MATERIAL_* */
    uint8_t mac, mac_behind_window, mac_active; /* BN_MAC_* */
    BnStep *steps;
    float perspective; /* 0: none */
    BnTransition *transitions;
    uint8_t keyframes; /* BN_KEYFRAMES_* */
    float keyframes_ms, keyframes_delay, keyframes_easing[4], keyframes_fps; /* fps 0: as often as the screen draws */
    uint32_t keyframes_times; /* 0: for ever */
    uint8_t ripple, ripple_borderless, ripple_foreground;
    uint32_t ripple_color; /* 0: the system's */
    float ripple_radius; /* 0: as far as the box goes */
    float elevation;
    uint32_t accent; /* 0: the system's */
    int cursor; /* BN_CURSOR_*, or -1: the one of the look */
    uint8_t bg_in_text, smooth, blur_behind_window, backface_hidden;
} BnEffects;

static inline void bn_effects_free(BnEffects *e) {
    free(e->filters); free(e->backdrop); free(e->points); free(e->mask.stops); free(e->steps); free(e->transitions);
    memset(e, 0, sizeof *e);
    e->cursor = -1;
}

/* How many follow, of which none is smaller than `least` bytes. */
static inline uint16_t bn_count(BnIn *in, size_t least) {
    uint16_t n = bn_u16(in);
    if ((size_t)(in->end - in->p) < (size_t)n * least) in->bad = 1;
    return in->bad ? 0 : n;
}

static inline BnFilter *bn_filters(BnIn *in, uint16_t *n) {
    *n = bn_count(in, 5);
    BnFilter *all = (BnFilter *)calloc(*n ? *n : 1, sizeof *all);
    for (int i = 0; i < *n && !in->bad; i++) {
        BnFilter *f = &all[i];
        f->kind = bn_u8(in);
        f->amount = bn_f32(in);
        if (f->kind != BN_FILTER_DROP_SHADOW) continue;
        f->shadow.blur = f->amount;
        f->shadow.x = bn_f32(in); f->shadow.y = bn_f32(in); f->shadow.color = bn_u32(in);
    }
    return all;
}

/* What a filter does to a color: four rows of red, green, blue, alpha and an offset, for channels from 0 to 1 in sRGB
 * that are not multiplied by their alpha. Gives 0 for a blur and a shadow, which change more than colors. */
static inline int bn_filter_matrix(const BnFilter *f, float m[20]) {
    static const float gray[3] = {0.2126f, 0.7152f, 0.0722f}, sat[3] = {0.213f, 0.715f, 0.072f};
    static const float sepia[9] = {0.393f, 0.769f, 0.189f, 0.349f, 0.686f, 0.168f, 0.272f, 0.534f, 0.131f};
    static const float turn[9] = {-0.213f, -0.715f, 0.928f, 0.143f, 0.140f, -0.283f, -0.787f, 0.715f, 0.072f};
    float v = f->amount, k = 1, add = 0, c = (float)cos(v * 0.017453292519943295), s = (float)sin(v * 0.017453292519943295);
    if (f->kind == BN_FILTER_BLUR || f->kind == BN_FILTER_DROP_SHADOW) return 0;
    if (f->kind == BN_FILTER_BRIGHTNESS) k = v;
    if (f->kind == BN_FILTER_CONTRAST) { k = v; add = (1 - v) / 2; }
    if (f->kind == BN_FILTER_INVERT) { k = 1 - 2 * v; add = v; }
    for (int i = 0; i < 20; i++) m[i] = i == 18 ? 1 : i % 6 == 0 ? k : i % 5 == 4 && i < 15 ? add : 0;
    if (f->kind == BN_FILTER_OPACITY) m[18] = v;
    for (int row = 0; row < 3; row++) for (int col = 0; col < 3; col++) {
        float own = row == col, *to = &m[row * 5 + col];
        if (f->kind == BN_FILTER_GRAYSCALE) *to = gray[col] * v + own * (1 - v);
        if (f->kind == BN_FILTER_SEPIA) *to = sepia[row * 3 + col] * v + own * (1 - v);
        if (f->kind == BN_FILTER_SATURATE) *to = sat[col] * (1 - v) + own * v;
        if (f->kind == BN_FILTER_HUE_ROTATE) *to = sat[col] * (1 - c) + own * c + turn[row * 3 + col] * s;
    }
    return 1;
}

static inline BnOffset bn_offset_of(BnIn *in) { BnOffset o; o.px = bn_f32(in); o.share = bn_f32(in); return o; }
static inline float bn_offset(BnOffset o, float whole) { return o.px + o.share * whole; }

/* The result belongs to the caller: end it with bn_effects_free. */
static inline BnEffects bn_effects(BnIn *in) {
    BnEffects e;
    memset(&e, 0, sizeof e);
    e.cursor = -1;
    uint32_t f = bn_u32(in);
    if (f & 1) e.filters = bn_filters(in, &e.n_filters);
    if (f & 2) e.backdrop = bn_filters(in, &e.n_backdrop);
    if (f & 4) e.blend = bn_u8(in);
    if (f & 8) {
        uint8_t kind = bn_u8(in);
        if (kind == 0) {
            e.shape = BN_SHAPE_INSET;
            for (int i = 0; i < 4; i++) e.inset[i] = bn_offset_of(in);
            for (int i = 0; i < 4; i++) e.inset_radius[i] = bn_f32(in);
        } else {
            e.shape = BN_SHAPE_POLYGON;
            e.even_odd = kind == 2;
            e.n_points = bn_count(in, 16);
            e.points = (BnSpot *)calloc(e.n_points ? e.n_points : 1, sizeof *e.points);
            for (int i = 0; i < e.n_points; i++) { e.points[i].x = bn_offset_of(in); e.points[i].y = bn_offset_of(in); }
        }
    }
    if (f & 16) { e.masked = 1; bn_gradient(in, &e.mask); }
    if (f & 32) {
        uint8_t g = bn_u8(in);
        e.glass = 1; e.glass_clear = g & 1; e.glass_interactive = (g & 2) != 0;
        e.glass_tint = bn_u32(in);
    }
    if (f & 64) e.material = (uint8_t)(bn_u8(in) + 1);
    if (f & 128) { e.mac = (uint8_t)(bn_u8(in) + 1); e.mac_behind_window = bn_u8(in); e.mac_active = bn_u8(in); }
    if (f & 256) {
        e.n_steps = bn_count(in, 5);
        e.steps = (BnStep *)calloc(e.n_steps ? e.n_steps : 1, sizeof *e.steps);
        for (int i = 0; i < e.n_steps; i++) { e.steps[i].kind = bn_u8(in); e.steps[i].amount = bn_f32(in); }
    }
    if (f & 512) e.perspective = bn_f32(in);
    if (f & 1024) {
        e.n_transitions = bn_count(in, 28);
        e.transitions = (BnTransition *)calloc(e.n_transitions ? e.n_transitions : 1, sizeof *e.transitions);
        for (int i = 0; i < e.n_transitions; i++) {
            BnTransition *t = &e.transitions[i];
            t->ms = bn_f32(in); t->delay = bn_f32(in); t->animate = bn_u32(in);
            for (int k = 0; k < 4; k++) t->easing[k] = bn_f32(in);
        }
    }
    if (f & 2048) {
        e.keyframes = (uint8_t)(bn_u8(in) + 1);
        e.keyframes_ms = bn_f32(in); e.keyframes_delay = bn_f32(in);
        for (int i = 0; i < 4; i++) e.keyframes_easing[i] = bn_f32(in);
        e.keyframes_times = bn_u32(in); e.keyframes_fps = bn_f32(in);
    }
    if (f & 4096) {
        uint8_t r = bn_u8(in);
        e.ripple = 1; e.ripple_borderless = r & 1; e.ripple_foreground = (r & 2) != 0;
        e.ripple_color = bn_u32(in); e.ripple_radius = bn_f32(in);
    }
    if (f & 8192) e.elevation = bn_f32(in);
    if (f & 0x4000) e.accent = bn_u32(in);
    if (f & 0x8000) e.cursor = bn_u8(in);
    e.bg_in_text = (f & 0x10000) != 0;
    e.smooth = (f & 0x20000) != 0;
    e.blur_behind_window = (f & 0x40000) != 0;
    e.backface_hidden = (f & 0x80000) != 0;
    return e;
}

/* The rounded rectangle that a box of w by h is cut to, for BN_SHAPE_INSET. Edges that would pass each other meet. */
static inline BnRect bn_inset(const BnEffects *e, float w, float h, float radius[4]) {
    float top = bn_offset(e->inset[0], h), right = bn_offset(e->inset[1], w);
    float bottom = bn_offset(e->inset[2], h), left = bn_offset(e->inset[3], w), k = 1;
    if (top + bottom > h && top + bottom > 0) { float all = top + bottom; top = top * h / all; bottom = bottom * h / all; }
    if (left + right > w && left + right > 0) { float all = left + right; left = left * w / all; right = right * w / all; }
    BnRect r = {left, top, w - left - right, h - top - bottom};
    for (int i = 0; i < 4; i++) radius[i] = e->inset_radius[i] > 0 ? e->inset_radius[i] : 0;
    for (int i = 0; i < 4; i++) { /* corner i and the next share the edges top, right, bottom, left */
        float sum = radius[i] + radius[(i + 1) % 4], edge = i % 2 ? r.h : r.w;
        if (sum > edge && edge / sum < k) k = edge / sum;
    }
    for (int i = 0; i < 4; i++) radius[i] *= k;
    return r;
}

/* `steps` as a matrix for points (x, y, z, 1) of the box, which is w by h large and turns around `t`'s origin: `m`
 * has four rows, m[0..3] is the first. `eye` is the `perspective` of the box around it, or 0, and puts the
 * viewer in front of `at`, a point of this box. In a flat window x' = (m0 x + m1 y + m3) / (m12 x + m13 y + m15), and
 * y' alike. */
static inline void bn_steps(const BnEffects *e, const BnTransform *t, float w, float h, float eye, float at_x, float at_y, double m[16]) {
    double ox = t->origin_x * w, oy = t->origin_y * h, a[16];
    for (int i = 0; i < 16; i++) m[i] = i % 5 == 0;
    if (eye > 0) { /* move(at) * perspective * move(-at) */
        m[2] = -at_x / eye; m[6] = -at_y / eye; m[14] = -1.0 / eye;
    }
    /* All columns after the move by the origin: m * T. */
    #define BN_THEN() do { double r[16]; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) { \
        r[i * 4 + k] = 0; for (int j = 0; j < 4; j++) r[i * 4 + k] += m[i * 4 + j] * a[j * 4 + k]; } memcpy(m, r, sizeof r); } while (0)
    #define BN_NEW() do { for (int i = 0; i < 16; i++) a[i] = i % 5 == 0; } while (0)
    BN_NEW(); a[3] = ox; a[7] = oy; BN_THEN();
    for (int i = 0; i < e->n_steps; i++) {
        double x = e->steps[i].amount, turn = x * 0.017453292519943295, s = sin(turn), c = cos(turn);
        BN_NEW();
        switch (e->steps[i].kind) {
        case BN_STEP_MOVE_X: a[3] = x; break;
        case BN_STEP_MOVE_Y: a[7] = x; break;
        case BN_STEP_SCALE: a[0] = a[5] = x; break;
        case BN_STEP_SCALE_X: a[0] = x; break;
        case BN_STEP_SCALE_Y: a[5] = x; break;
        case BN_STEP_ROTATE: a[0] = c; a[1] = -s; a[4] = s; a[5] = c; break;
        case BN_STEP_ROTATE_X: a[5] = c; a[6] = -s; a[9] = s; a[10] = c; break;
        case BN_STEP_ROTATE_Y: a[0] = c; a[2] = s; a[8] = -s; a[10] = c; break;
        case BN_STEP_SKEW_X: a[1] = tan(turn); break;
        case BN_STEP_SKEW_Y: a[4] = tan(turn); break;
        case BN_STEP_PERSPECTIVE: if (x > 0) a[14] = -1 / x; break;
        default: break;
        }
        BN_THEN();
    }
    BN_NEW(); a[3] = -ox; a[7] = -oy; BN_THEN();
    #undef BN_THEN
    #undef BN_NEW
}

/* The determinant of what is left of `m` without a row and a column. */
static inline double bn_minor(const double m[16], int row, int column) {
    double a[9];
    for (int i = 0, n = 0; i < 16; i++) if (i / 4 != row && i % 4 != column) a[n++] = m[i];
    return a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]);
}

/* Whether a box with this matrix is turned away, and not just mirrored: with `backface_hidden` nothing of it is drawn then. */
static inline int bn_shows_back(const double m[16]) {
    double all = m[0] * bn_minor(m, 0, 0) - m[1] * bn_minor(m, 0, 1) + m[2] * bn_minor(m, 0, 2) - m[3] * bn_minor(m, 0, 3);
    return bn_minor(m, 2, 2) * all < 0;
}

/* One way that a box stays in sight: its place moves by bn_stay when what is around it is scrolled to `scroll`. */
typedef struct { float from, most, until, least; } BnStay;
typedef struct { uint64_t scroller; /* 0: it does not stay any more */ BnStay x, y; } BnStick;
static inline BnStay bn_stay_of(BnIn *in) { BnStay s; s.from = bn_f32(in); s.most = bn_f32(in); s.until = bn_f32(in); s.least = bn_f32(in); return s; }
static inline BnStick bn_stick(BnIn *in) { BnStick s; s.scroller = bn_u64(in); s.x = bn_stay_of(in); s.y = bn_stay_of(in); return s; }
static inline float bn_stay(BnStay s, float scroll) {
    float on = scroll - s.from < s.most ? scroll - s.from : s.most, back = scroll - s.until > -s.least ? scroll - s.until : -s.least;
    return on > 0 ? on : back < 0 ? back : 0;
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

/* Followed by `spans` times bn_span, then by bn_text_more. */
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

/* What few texts say of their letters, for a span or a field. */
enum { BN_UNDER_SOLID, BN_UNDER_DOUBLE, BN_UNDER_DOTTED, BN_UNDER_DASHED, BN_UNDER_WAVY };
enum { BN_RAISE_NONE, BN_RAISE_SUB, BN_RAISE_SUPER, BN_RAISE_TOP, BN_RAISE_BOTTOM, BN_RAISE_MIDDLE, BN_RAISE_POINTS, BN_RAISE_SHARE };
enum { BN_RUNS_AUTO, BN_RUNS_LTR, BN_RUNS_RTL };
typedef struct { BnStr tag; uint32_t value; } BnFeature; /* OpenType, such as "tnum" */
typedef struct { BnStr tag; float value; } BnAxis;       /* of a variable font, such as "wdth" */
typedef struct { float x, y, blur; uint32_t color; } BnTextShadow;
typedef struct {
    uint32_t line_color; /* of underlines and strikes; 0: the text's */
    uint8_t line_form;   /* BN_UNDER_* */
    float line_width;    /* 0: the font's */
    uint8_t has_line_offset;
    float line_offset;   /* from the baseline down */
    uint8_t n_shadows; BnTextShadow shadows[8];
    uint8_t raise;       /* BN_RAISE_* */
    float raise_by;      /* up from the baseline: points, or a share of the line's height */
    uint8_t n_features; BnFeature features[32];
    uint8_t n_axes; BnAxis axes[16];
    float bg_radius, bg_pad_x, bg_pad_y; /* of the box behind the letters, `bg` */
    uint8_t has_copies;
    BnStr copies;        /* what a copy of the span has in its place */
    BnStr lang;          /* "ja"; empty: the app's */
    uint8_t antialiased;
} BnLetters;
static inline BnLetters bn_letters(BnIn *in) {
    BnLetters l;
    memset(&l, 0, sizeof l);
    uint32_t len = bn_u32(in);
    if (in->bad || (size_t)(in->end - in->p) < len) { in->bad = 1; return l; }
    BnIn own = {in->p, in->p + len, 0};
    in->p += len;
    uint32_t f = bn_u32(&own);
    if (f & 1) { l.line_color = bn_u32(&own); l.line_form = bn_u8(&own); l.line_width = bn_f32(&own); l.has_line_offset = bn_u8(&own); l.line_offset = bn_f32(&own); }
    if (f & 2) {
        for (int n = bn_count(&own, 16); n > 0; n--) {
            BnTextShadow s;
            s.x = bn_f32(&own); s.y = bn_f32(&own); s.blur = bn_f32(&own); s.color = bn_u32(&own);
            if (l.n_shadows < 8) l.shadows[l.n_shadows++] = s;
        }
    }
    if (f & 4) { l.raise = bn_u8(&own); l.raise_by = bn_f32(&own); }
    if (f & 8) {
        for (int n = bn_count(&own, 8); n > 0; n--) {
            BnFeature x;
            x.tag = bn_str(&own); x.value = bn_u32(&own);
            if (l.n_features < 32) l.features[l.n_features++] = x;
        }
    }
    if (f & 16) {
        for (int n = bn_count(&own, 8); n > 0; n--) {
            BnAxis x;
            x.tag = bn_str(&own); x.value = bn_f32(&own);
            if (l.n_axes < 16) l.axes[l.n_axes++] = x;
        }
    }
    if (f & 32) { l.bg_radius = bn_f32(&own); l.bg_pad_x = bn_f32(&own); l.bg_pad_y = bn_f32(&own); }
    if (f & 64) { l.has_copies = 1; l.copies = bn_str(&own); }
    if (f & 128) l.lang = bn_str(&own);
    l.antialiased = (f & 256) != 0;
    if (own.bad) in->bad = 1;
    return l;
}

/* What few texts say as a whole. It stands behind all spans: go past them with a copy of the BnIn, read this, and then,
 * if `letters` is set, one bn_letters for each span, in the same order. */
typedef struct {
    float indent;       /* of the first line */
    uint8_t runs;       /* BN_RUNS_* */
    uint8_t clipped;    /* a text that is too long is cut off without an ellipsis */
    uint32_t selection; /* behind what is selected; 0: the system's */
    uint8_t letters;
} BnTextMore;
static inline BnTextMore bn_text_more(BnIn *in) {
    BnTextMore m;
    memset(&m, 0, sizeof m);
    uint32_t f = bn_u32(in);
    if (f & 1) m.indent = bn_f32(in);
    if (f & 2) m.runs = bn_u8(in);
    m.clipped = (f & 4) != 0;
    if (f & 8) m.selection = bn_u32(in);
    m.letters = (f & 16) != 0;
    return m;
}

typedef struct {
    uint8_t fit; uint32_t tint; float density; BnStr uri;
    BnSpot at; /* where it is, by bn_offset of the room that is left, or missing */
    uint8_t hard_pixels; float blur;
} BnImage;
static inline BnImage bn_image(BnIn *in) {
    BnImage i;
    i.fit = bn_u8(in); i.tint = bn_u32(in); i.density = bn_f32(in); i.uri = bn_str(in);
    i.at.x = bn_offset_of(in); i.at.y = bn_offset_of(in); i.hard_pixels = bn_u8(in); i.blur = bn_f32(in);
    return i;
}

/* purpose: 0 text, 1 password, 2 email, 3 number, 4 phone, 5 url, 6 search */
typedef struct { uint8_t purpose, align, multiline, read_only; uint32_t max_len, hint_color; BnTextStyle style; BnStr hint, text; } BnField;
static inline BnField bn_field(BnIn *in) {
    BnField f;
    f.purpose = bn_u8(in); f.align = bn_u8(in); f.multiline = bn_u8(in); f.read_only = bn_u8(in);
    f.max_len = bn_u32(in); f.hint_color = bn_u32(in); f.style = bn_text_style(in); f.hint = bn_str(in); f.text = bn_str(in);
    return f;
}

/* What few fields say, behind bn_field: the color of the caret and behind what is selected (0: the system's), and
 * which way it runs. bn_letters follows if `letters` is set. */
typedef struct { uint32_t caret, selection; uint8_t runs, letters; } BnFieldMore;
static inline BnFieldMore bn_field_more(BnIn *in) {
    BnFieldMore m;
    memset(&m, 0, sizeof m);
    uint32_t f = bn_u32(in);
    if (f & 1) m.caret = bn_u32(in);
    if (f & 2) m.selection = bn_u32(in);
    if (f & 4) m.runs = bn_u8(in);
    m.letters = (f & 8) != 0;
    return m;
}

typedef struct { uint8_t kind; double value, lo, hi; BnStr label; } BnControl;
static inline BnControl bn_control(BnIn *in) {
    BnControl c;
    c.kind = bn_u8(in); c.value = bn_f64(in); c.lo = bn_f64(in); c.hi = bn_f64(in); c.label = bn_str(in);
    return c;
}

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
} BnScroll;
static inline BnScroll bn_scroll(BnIn *in) {
    BnScroll s;
    s.x = bn_u8(in); s.y = bn_u8(in); s.bars = bn_u8(in); s.by_user = bn_u8(in); s.bounce = bn_u8(in); s.smooth_wheel = bn_u8(in);
    s.wheel = bn_f32(in); s.fling = bn_f32(in);
    s.bar_inset.top = bn_f32(in); s.bar_inset.right = bn_f32(in); s.bar_inset.bottom = bn_f32(in); s.bar_inset.left = bn_f32(in);
    s.zoom_min = bn_f32(in); s.zoom_max = bn_f32(in); s.drag_keyboard = bn_u8(in); s.tap_keyboard = bn_u8(in);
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
    float long_ms;   /* holding it so long is a long press, 0 if it is none */
    uint8_t finds;   /* BN_FINDS_* */
} BnTouch;
static inline BnTouch bn_touch(BnIn *in) {
    BnTouch t;
    t.slop.top = bn_f32(in); t.slop.right = bn_f32(in); t.slop.bottom = bn_f32(in); t.slop.left = bn_f32(in);
    t.ways = bn_u8(in); t.for_good = bn_u8(in); t.long_ms = bn_f32(in); t.finds = bn_u8(in);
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
    return a;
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
    BN_EV_ZOOMED    /* a: how many times its size a scrolling node shows its content */
};
enum { BN_PINCH_START, BN_PINCH_MOVE, BN_PINCH_END, BN_PINCH_CANCEL };
enum { BN_SCROLL_REST, BN_SCROLL_DRAG, BN_SCROLL_GLIDE };
/* What is dropped or pasted comes as a text of parts with \x1e between them. The first letter of each says what it is: */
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
 * another program ends it. The app may turn it down: see BN_OP_ANSWER. */
enum { BN_CLOSE_WINDOW, BN_CLOSE_QUIT, BN_CLOSE_LOGOUT, BN_CLOSE_TERMINATE };
/* BN_EV_FACTS says what surrounds the app besides the window. Send all that the host knows once,
 * before or behind the first BN_EV_ENV, and later what changed. A name that is never sent leaves the app
 * with what `Env` in native/surroundings.blood starts with; one that the core does not know is skipped.
 *   text_scale     what the user set for texts: 1.3. The core makes them larger, so draw the sizes given
 *   accent         the color chosen for what stands out, as 8 hexadecimal digits, or nothing
 *   screen_reader  0 or 1, as all that is a yes or no
 *   background     nothing of the app can be seen
 *   woke           the computer woke up; the value says nothing
 *   network        of: none wifi cellular wired other, expensive constrained cellular-off, with spaces
 *   device         desktop, phone, tablet, tv, terminal
 *   version        of the system: 15.2.1
 *   width_class    compact, regular or nothing, where the system says so itself; the same for height_class
 *   can            what the platform can do, with spaces: hide restart haptics app-settings announce
 *                  windows tray back stick
 *   clock          milliseconds since 1970 in UTC, a space, and how many minutes the user is ahead of UTC.
 *                  At the start, after sleep, and when the user changes the clock or travels
 *   languages      what the user reads, the best first: de-AT,en
 *   time_zone      Europe/Vienna
 *   hours          12 or 24, if the user set it; nothing if the language says
 *   first_weekday  mon, tue ... in the same way
 *   units          metric, us, uk
 *   temperature    celsius, fahrenheit
 *   short_date     how the user writes one, where the system has a setting for it: dd.MM.yy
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

/* What a host has to draw of BN_OP_EFFECTS, field by field. All of it can be left out: the box then looks plainer, and
 * BN_OP_LOOK already has what comes nearest. The operation says all there is each time, so what it leaves out is gone,
 * and a host that keeps the last BnEffects of a node beside its look needs nothing else.
 *
 * - `filters`, over the box and all in it, the first one first, as CSS `filter`. `blur` of the look has the blurs
 *   among them for hosts that draw nothing else: with `filters` it does not count. A blur that is alone comes only there.
 *   bn_filter_matrix says what one does to colors. The shadow is one of all that is drawn, as far as it is opaque.
 * - `backdrop`: the same over what is already drawn behind the box, inside of its corners or shape.
 * - `blend`: how the box, once drawn, goes onto what is behind it, as CSS `mix-blend-mode`.
 * - `shape`: everything the box draws, with what is in it, is cut to a rounded rectangle (bn_inset) or a polygon (its
 *   points by bn_offset of the box's width and height). The core has seen to it that nothing outside is pressed.
 * - `mask`: the box and all in it are drawn as far as this gradient over the box is opaque.
 * - `bg_in_text`: the background and the gradients of a text are seen only through its letters, `background-clip: text`. The
 *   letters themselves are drawn in the color they have, which is mostly clear.
 * - `smooth`: corners as of iOS icons (`cornerCurve = .continuous`).
 * - `glass`: iOS 26 and macOS 26 `UIGlassEffect`, `NSGlassEffectView`: clear or regular, following fingers if
 *   `glass_interactive`, with a tint. Where there is none, the background says enough.
 * - `material`: a system material of Apple's; elsewhere, a blurred backdrop comes near it.
 * - `mac`: `NSVisualEffectView` with this material, of what is behind the window or only behind the box, looking as
 *   in the window that is used always, never, or if it is that window.
 * - `steps`: the whole transform, now also around the other axes. If there are steps, `transform` of the look
 *   gives way to them, but for its origin; it has the same without depth. bn_steps makes a matrix of them.
 * - `perspective`: how far the eye is from what is in this box, for the steps of the boxes right in it. It looks at
 *   the middle of this box.
 * - `backface_hidden`: nothing of the box is drawn while it is turned away: bn_shows_back.
 * - `transitions`: like the one of the look, each for some groups. The last one with a group counts, and the one
 *   of the look comes before all of them. BN_ANIMATE_COLORS goes for `accent`, BN_ANIMATE_TRANSFORM for
 *   `steps`, BN_ANIMATE_OPACITY for the filters.
 * - `keyframes`: goes on by itself for `keyframes_ms` each time, after a delay, `keyframes_times` times or for ever: a turn; growing to
 *   twice the size while it fades to nothing, in the first three quarters; to half the opacity and back; or up by a
 *   quarter of its height and back. Not with BN_ENV_LESS_MOTION: the box stands as it is.
 * - `ripple`, `elevation`: Android's wave from where a finger is, and its shadow. Elsewhere nothing.
 * - `accent`: the color of the system's own control in a node of BN_KIND_CONTROL, and of the caret and selection of a field.
 * - `cursor`: in place of the one of the look, where the system has it.
 * - `blur_behind_window`: Windows 11 blurs what is behind a transparent window.
 *
 * BN_OP_STICK only comes to a host that says `can stick`. While the node `scroller` is scrolled to x and y (what
 * BN_EV_SCROLL tells) the node stands at its frame, moved by bn_stay(s.x, x) and bn_stay(s.y, y), but
 * not while that node is zoomed. It moves with each frame of the scrolling, before the app hears of it. Without `can stick`
 * the core moves the node itself after each BN_EV_SCROLL, one frame late.
 *
 * Of a picture: `at` is where it stands in its box once `fit` says how large it is: its left edge at
 * bn_offset(at.x, room), where room is the box's width less its own, which is less than nothing where it is cut. `hard_pixels`
 * enlarges it without smoothing. `blur` blurs the picture itself; the box's edge stays sharp. */

/* What a host has to draw of bn_text_more, bn_letters and bn_field_more, field by field. What it leaves out changes only how the
 * text looks, but it has to measure (native_measure) what it draws: `indent`, `runs`, `raise`, features, axes, `lang` and
 * `bg_pad_x` can make a text wider or higher.
 *
 * - `indent`: the first line starts this far from where the others do. `runs`: which way it runs and where it starts,
 *   in place of what its first letter says. `clipped`: no ellipsis where it is cut.
 * - `selection`: behind the selected letters. The letters keep their color.
 * - `line_*`: underlines and strikes, as CSS `text-decoration-*` and `text-underline-offset`.
 * - `shadows`: drawn behind the letters, the last one first.
 * - `raise`: as CSS `vertical-align`. SUB and SUPER as the font has it, or a fifth of the size down and a third up. TOP and
 *   BOTTOM: with the top or the bottom of the letters around it; MIDDLE: its middle half an x above the baseline;
 *   POINTS and SHARE as they say. The letters are as large as their size says in any case.
 * - `bg_*`: `bg` of a span is as high as its font, on each line a box of its own with these corners. `bg_pad_x` is room
 *   within the line at the two ends of the span, which `bg` fills; `bg_pad_y` makes only `bg` higher.
 * - `copies`: a copy of selected text has this in place of the span, if any letter of it is selected. The core uses it
 *   for the ellipsis of a text that it cut itself, and for hidden words, whose color is then nearly clear.
 * - `lang`: which forms of letters the font takes, where lines may break, and the voice of a screen reader.
 * - `antialiased`: macOS only: thinner letters, without the thickening of light text.
 *
 * Where an ellipsis goes at the start or in the middle, smaller letters, lines that break early and a text that sits
 * lower in its box are all worked out by the core: a host sees another text or another padding.
 *
 * Links: a node with links has BN_WANTS_TOUCH and BN_WANTS_HOVER if they look different under the pointer, and the core finds out
 * which one that is. On hosts with BN_ENV_CORE_KEYS it can have the focus, and the core has Tab and Enter. The press on
 * a link is BN_EV_LINK as ever. */

/* What a host has to do about fingers, fields and drops. Everything here is new in version 4 and can be left out: what is missing
 * then does nothing, and says nothing wrong.
 *
 * - Fingers. The innermost node with BN_WANTS_POINTER hears of each finger that goes down in it, with its
 *   number, until that is lifted, wherever it goes: down, every move, up, or cancelled if the system takes it.
 *   So it does of a mouse, also without a button (BN_POINTER_HOVER), and of its buttons at the side, 3 and 4,
 *   which go to the window's own node (1) if nothing else wants them. The core makes drags, pinches and long
 *   presses of it.
 * - Such a node with BN_OP_TOUCH and without `for_good` shares its fingers: presses, scroll views and the menu
 *   work as if it were not there, but a finger that goes one of its `ways` must not scroll anything yet.
 *   BN_OP_FINGER follows as soon as it is clear whose it is. With 0 it may scroll, from where it is by then.
 *   With a node all else that the finger did is over: no press, no scrolling, no menu; send BN_EV_ACTIVE and
 *   BN_EV_SCROLLING for what ended, and go on with BN_EV_POINTER. Both can come more than once for a finger.
 * - `slop`: the node takes fingers and presses there, too, unless something in front does.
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
 *   is typed into a field with `secret`.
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
 * And what came with version 3:
 *
 * - BN_WANTS_TEXT: while such a node has the focus the system's input methods work in it. Send what
 *   they and the keyboard type as BN_EV_KEY_TEXT, what is composed as BN_EV_COMPOSE (an empty text at
 *   its end), and what they leave as BN_EV_KEY, Tab among it. BN_OP_TYPE_AT says where the caret is, for
 *   the window of the input method.
 * - BN_OP_PASTE: read the clipboard and answer with BN_EV_PASTE, also if it holds no text.
 * - BN_WANTS_LOAD: send BN_EV_LOADED when a new picture can be shown or cannot be read, and when a
 *   node whose picture is there already comes to want it.
 * - The place of a drop in a and b.
 * - The place of a key and what it types without modifiers, for shortcuts.
 * - BN_ENV_MAXIMIZED and the like, where there are windows.
 * - Of what BN_OP_ACCESS says, whatever the system has a word for. An empty `value` takes back the one
 *   before. When assistive technology asks a node with `ranged` for more or less, send ArrowUp or
 *   ArrowDown to it as a key that goes down.
 * - Where there are windows: BN_WINDOW_DRAG is a title bar, with all that the system does there on a double
 *   click or the secondary button, but what can be pressed in it is pressed. BN_RESIZE_* sizes the
 *   window, under the system's cursor for that edge. BN_OP_RESTORE undoes minimized, maximized and full
 *   screen at once. If a loop of the system runs while the window is sized, bn_turn lets the app answer
 *   before the frame is painted.
 * - A press of the main button on an empty place takes the focus out of a field, see leave_field in
 *   gtk_input.c. For Escape desktop/run.blood sees to it.
 * - A link that is dropped comes as BN_EV_DROP_TEXT with its address.
 * - Start and end of a text go by the system's language (BN_ENV_RTL). The core has turned them round
 *   already where a part of the window is written the other way. */

#endif
