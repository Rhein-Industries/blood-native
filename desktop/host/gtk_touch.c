// Ported from nsh crates/nsh-platform-linux/src/input.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The mouse, pens and fingers as they are. The views that ask for them are told of each one from where it went down
 * until it is lifted, and the core makes drags, pinches and long presses of that. What GTK's own gestures do with the
 * mouse goes on beside it. Until the core says that a finger belongs to a view, it can press what it is on,
 * scroll it, zoom it or ask for its menu, which is found out here. */
#include "gtk_host.h"
#include <math.h>

enum { FINGERS = 16, SLOP = 8, LONG_PRESS = 500, ACTIVE_LATE = 130 };

/* A view that may go away in the meantime. */
typedef struct { uint64_t id; guint64 born; } Ref;
static Ref ref(BnView *v) { return v ? (Ref){v->id, v->born} : (Ref){0, 0}; }
static BnView *held(Ref r) {
    BnView *v = r.id ? bn_find(r.id) : NULL;
    return v && v->born == r.born ? v : NULL;
}

/* The next view outwards, also from an overlay to nothing. */
static BnView *around(BnView *v) { return v->parent_id ? bn_find(v->parent_id) : NULL; }
static gboolean is_native(BnView *v) { return v->inner && !v->holder; }
/* A tap on words that can be selected is one on what is around them, too. */
static gboolean takes_taps(BnView *v) { return is_native(v) && !v->layout; }

static BnView *view_at(double x, double y, GtkWidget **hit) {
    *hit = gtk_widget_pick(GTK_WIDGET(bn_stage), x, y, GTK_PICK_INSENSITIVE);
    return bn_owner(*hit);
}

static gboolean is_bar(GtkWidget *hit) { return hit && (GTK_IS_SCROLLBAR(hit) || gtk_widget_get_ancestor(hit, GTK_TYPE_SCROLLBAR)); }

/* The innermost view that asks for what points at `v`. */
static BnView *hears_pointer(BnView *v) {
    while (v && !(v->wants & BN_WANTS_POINTER && !(v->wants & BN_DISABLED))) v = around(v);
    return v;
}

/* ---- telling of it ---- */

enum { PLACE_LEN = 5 * G_ASCII_DTOSTR_BUF_SIZE };

static void add_number(char *out, double x) {
    char one[G_ASCII_DTOSTR_BUF_SIZE];
    if (*out) g_strlcat(out, "\x1f", PLACE_LEN);
    g_strlcat(out, g_ascii_formatd(one, sizeof one, "%.7g", x), PLACE_LEN);
}

static graphene_point_t inside(BnView *v, double x, double y) {
    graphene_point_t p = GRAPHENE_POINT_INIT((float)x, (float)y), at;
    return gtk_widget_compute_point(GTK_WIDGET(bn_stage), GTK_WIDGET(v), &p, &at) ? at : p;
}

static BnHow how_now = {BN_POINTS_MOUSE, -1, 0, 0}; /* what the mouse is right now: it may be a pen */
static uint32_t mods_now;

static void push(BnView *v, uint32_t phase, uint32_t button, uint32_t buttons, double x, double y, int clicks, uint32_t number, const BnHow *how) {
    char text[PLACE_LEN] = "";
    graphene_point_t at = inside(v, x, y);
    add_number(text, x);
    add_number(text, y);
    if (how->pressure >= 0) { add_number(text, (double)how->pressure); add_number(text, (double)how->right); add_number(text, (double)how->down); }
    bn_push((BnEvent){.kind = BN_EV_POINTER, .id = v->id, .a = (double)at.x, .b = (double)at.y, .c = clicks, .d = number, .mods = mods_now,
        .code = phase | button << 8 | (uint32_t)how->points << 16 | buttons << 24, .text = text});
}

/* ---- taking it from GTK ---- */

/* A gesture that follows one finger or the mouse and does nothing until it claims it: then all others below lose it. */
static GtkGesture *follow(void) {
    GtkGesture *g = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    gtk_widget_add_controller(GTK_WIDGET(bn_stage), GTK_EVENT_CONTROLLER(g));
    return g;
}

/* The gesture of one that was lifted still has to hear of that. */
static GPtrArray *over;

static void let_go(GtkGesture **g) {
    if (!*g) return;
    if (!over) over = g_ptr_array_new();
    g_ptr_array_add(over, *g);
    *g = NULL;
}

static void drop_over(void) {
    for (guint i = 0; over && i < over->len; i++) gtk_widget_remove_controller(GTK_WIDGET(bn_stage), over->pdata[i]);
    if (over) g_ptr_array_set_size(over, 0);
}

static void claim(GtkGesture *g) { if (g) bn_claim(g); }

/* ---- the mouse ---- */

enum { MAIN = 0, SECOND = 2, SIDE_BACK = 3, BUTTONS = 5 };
static struct {
    uint32_t down;     /* the buttons, as bits */
    Ref raw[BUTTONS];  /* who hears of each */
    uint32_t moves;    /* the button that a move is told of */
    double x, y;
    gboolean inside;
    GtkGesture *gesture;
} mouse;

gboolean bn_mouse_is_down(void) { return mouse.down != 0; }

static gboolean any_finger(void);
gboolean bn_is_pressing(void) { return (mouse.down & 1 || any_finger()) && !(mods_now & BN_SHIFT); }

BnView *bn_mouse_raw(void) {
    BnView *v = mouse.down & 1 ? held(mouse.raw[MAIN]) : NULL;
    return v && !v->shares ? v : NULL;
}

/* Whether a widget of GTK's between the pointer and `v` has its own use for a press: a field, a control, a text
 * that can be selected, the bar of a view that scrolls. */
static gboolean is_for_native(GtkWidget *hit, BnView *v) {
    if (is_bar(hit)) return TRUE;
    for (BnView *on = bn_owner(hit); on && on != v; on = around(on)) if (is_native(on)) return TRUE;
    return FALSE;
}

/* A view that comes not to want the mouse any more hears no end of it: the core forgets it as well. */
static void tell_mouse(uint32_t button, uint32_t phase, int clicks) {
    BnView *v = held(mouse.raw[button]);
    if (v && (v->wants & BN_WANTS_POINTER || button >= SIDE_BACK)) push(v, phase, button, mouse.down, mouse.x, mouse.y, clicks, 0, &how_now);
}

gboolean bn_mouse_down(uint32_t button, double x, double y) {
    GtkWidget *hit;
    BnView *on = view_at(x, y, &hit);
    drop_over();
    if (button >= BUTTONS) return FALSE;
    gboolean first = !mouse.down;
    mouse.x = x;
    mouse.y = y;
    mouse.down |= 1u << button;
    mouse.raw[button] = (Ref){0, 0};
    if (button < SIDE_BACK && first && bn_press_beside(hit, on, button == MAIN)) return TRUE;
    BnView *v = !on || !gtk_widget_is_sensitive(hit) ? NULL : hears_pointer(on);
    if (v && button < SIDE_BACK && is_for_native(hit, v)) v = NULL;
    /* Those at the side go back and forward, which is for the page if nobody else wants them. */
    if (!v && button >= SIDE_BACK) v = bn_find(1);
    if (first || !held(mouse.raw[mouse.moves])) mouse.moves = button;
    mouse.raw[button] = ref(v);
    if (!v) return FALSE;
    push(v, BN_POINTER_DOWN, button, mouse.down, x, y, bn_count_clicks(v, button, x, y), 0, &how_now);
    if (button == MAIN) { let_go(&mouse.gesture); mouse.gesture = follow(); }
    return FALSE;
}

void bn_mouse_move(double x, double y) {
    gboolean moved = !mouse.inside || x != mouse.x || y != mouse.y;
    mouse.x = x;
    mouse.y = y;
    mouse.inside = TRUE;
    if (!moved) return;
    if (mouse.down) { tell_mouse(mouse.moves, BN_POINTER_MOVE, 1); return; }
    GtkWidget *hit;
    BnView *v = hears_pointer(view_at(x, y, &hit));
    if (v) push(v, BN_POINTER_HOVER, 0, 0, x, y, 1, 0, &how_now);
}

static void ends(uint32_t button, uint32_t phase) {
    mouse.down &= ~(1u << button);
    tell_mouse(button, phase, 1);
    mouse.raw[button] = (Ref){0, 0};
    for (uint32_t i = 0; button == mouse.moves && i < BUTTONS; i++) if (mouse.down & 1u << i) { mouse.moves = i; break; }
    if (button == MAIN) { let_go(&mouse.gesture); bn_pointer_lifted(); }
}

void bn_mouse_up(uint32_t button, double x, double y) {
    if (button >= BUTTONS || !(mouse.down & 1u << button)) return;
    mouse.x = x;
    mouse.y = y;
    ends(button, BN_POINTER_UP);
}

/* A menu that opens takes the pointer without a word, and nobody hears of the release then. */
static void check_buttons(GdkModifierType state) {
    static const struct { uint32_t button; GdkModifierType mask; } all[] = {{MAIN, GDK_BUTTON1_MASK}, {1, GDK_BUTTON2_MASK}, {SECOND, GDK_BUTTON3_MASK}};
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++) if (mouse.down & 1u << all[i].button && !(state & all[i].mask)) ends(all[i].button, BN_POINTER_CANCEL);
}

/* ---- fingers ---- */

typedef enum {
    WAITS,   /* it went down, and may still press */
    SCROLLS, /* `pan` */
    ZOOMS,   /* `pan`, together with the finger `other` */
    OWNED,   /* it belongs to `raw`, or to whom the core gave it */
    DONE     /* GTK has it, or it has done all that it can do */
} State;

typedef struct {
    gpointer key; /* GTK's name for it, NULL if the place is free */
    State state;
    double x, y, from_x, from_y;
    double at;          /* when it was heard of last */
    double vx, vy;      /* points per millisecond */
    Ref raw;            /* is told of it */
    Ref hit, press, pan, caught;
    char *link;         /* it may press this in `press` */
    uint8_t ways;       /* where it goes for somebody who waits for that */
    gboolean free, at_once; /* it may scroll, and without going far first */
    gboolean given;     /* the core gave it to somebody */
    gboolean stays;     /* it went where `raw` keeps it */
    gboolean active;    /* `press` looks pressed */
    int other;
    guint late, hold;   /* when it looks pressed, and when it is a long press */
    GtkGesture *gesture;
} Finger;

static Finger fingers[FINGERS];

static gboolean any_finger(void) {
    for (int i = 0; i < FINGERS; i++) if (fingers[i].key) return TRUE;
    return FALSE;
}

/* Two fingers that zoom a view: how far they were apart, and what of the content was between them. */
static struct { double span, zoom; graphene_point_t of; } pinch;

static uint32_t number(const Finger *f) { return (uint32_t)(f - fingers) + 1; }

static void tell(Finger *f, uint32_t phase) {
    static const BnHow finger = {BN_POINTS_TOUCH, -1, 0, 0};
    BnView *v = held(f->raw);
    if (v && v->wants & BN_WANTS_POINTER) push(v, phase, 0, phase == BN_POINTER_DOWN || phase == BN_POINTER_MOVE, f->x, f->y, 1, number(f), &finger);
}

static void show_pressed(Finger *f, gboolean on) {
    BnView *v = held(f->press);
    if (f->active == on) return;
    f->active = on;
    if (v && !f->link) bn_set_active(v, on);
}

static void stop_timer(guint *t) { if (*t) g_source_remove(*t); *t = 0; }

/* It presses nothing any more. */
static void no_press(Finger *f) {
    show_pressed(f, FALSE);
    stop_timer(&f->late);
    stop_timer(&f->hold);
    f->press = (Ref){0, 0};
}

static double way_from_start(const Finger *f) { return hypot(f->x - f->from_x, f->y - f->from_y); }

/* The view whose menu holding a finger on `v` opens, unless something further in has another use for that. Fields
 * and texts have GTK's own. */
static BnView *has_menu(BnView *v) {
    if (v && (v->edit || (v->inner && v->kind == BN_KIND_TEXT))) return NULL;
    for (; v; v = around(v)) {
        if (v->touch.long_ms > 0) return NULL;
        if (v->wants & BN_WANTS_CONTEXT) return v;
    }
    return NULL;
}

static gboolean on_late(gpointer data) {
    Finger *f = data;
    f->late = 0;
    if (f->state == WAITS && way_from_start(f) < SLOP) show_pressed(f, TRUE);
    return G_SOURCE_REMOVE;
}

static gboolean on_hold(gpointer data) {
    Finger *f = data;
    f->hold = 0;
    BnView *v = has_menu(held(f->hit));
    if (f->state != WAITS || f->at_once || !v) return G_SOURCE_REMOVE;
    no_press(f);
    f->state = DONE;
    claim(f->gesture);
    graphene_point_t p = inside(v, f->from_x, f->from_y);
    bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = v->id, .a = (double)p.x, .b = (double)p.y, .mods = mods_now});
    return G_SOURCE_REMOVE;
}

/* ---- where a finger went down ---- */

static gboolean in_scroller(BnView *v) {
    for (; v; v = around(v)) if (v->holder && (bn_scroll_gives(v, 1, 1) || bn_scroll_way(v, 1, 1) || bn_scroll_way(v, -1, -1))) return TRUE;
    return FALSE;
}

/* What is pressed at a point: a link, or a view. What GTK has its own use for is GTK's. */
static BnView *pressed_at(BnView *hit, double x, double y, const char **link) {
    for (BnView *v = hit; v; v = around(v)) {
        graphene_point_t p = inside(v, x, y);
        if ((*link = bn_link_at(v, (double)p.x, (double)p.y))) return v;
        if (takes_taps(v)) return NULL;
        if (v->wants & BN_WANTS_PRESS) return v;
        if (v->wants & BN_WANTS_POINTER && !v->shares) return NULL;
    }
    return NULL;
}

/* A press on a title bar or an edge that the app draws is for GTK's gestures, and so are a slider and a scroll bar. */
static gboolean is_for_gtk(GtkWidget *hit, BnView *on) {
    if (is_bar(hit) || (on->inner && GTK_IS_RANGE(on->inner))) return TRUE;
    for (BnView *v = on; v; v = around(v)) {
        if (v->wants & (BN_WANTS_PRESS | BN_WANTS_POINTER) || is_native(v)) return FALSE;
        if (v->wants & (BN_WINDOW_DRAG | BN_RESIZE_ANY)) return TRUE;
    }
    return FALSE;
}

static void zoom_begins(Finger *f);

static gboolean goes_down(Finger *f) {
    GtkWidget *hit;
    BnView *on = view_at(f->x, f->y, &hit);
    f->state = DONE;
    if (bn_press_beside(hit, on, FALSE)) return TRUE;
    if (!on) { bn_leave_field(hit, on); return FALSE; }
    if (!gtk_widget_is_sensitive(hit)) return FALSE;
    f->hit = ref(on);
    if (is_for_gtk(hit, on)) return FALSE;
    f->state = WAITS;
    BnView *caught = NULL, *raw = hears_pointer(on);
    for (BnView *v = on; v; v = around(v)) if (v->holder && bn_scroll_catch(v)) caught = v;
    f->caught = ref(caught);
    const char *link = NULL;
    BnView *press = caught ? NULL : pressed_at(on, f->x, f->y, &link);
    f->press = ref(press);
    f->link = g_strdup(link);
    if (raw && !raw->shares) {
        /* It has all of its fingers for itself, but not those on something that scrolls or edits inside of it. */
        for (BnView *v = on; v != raw; v = around(v)) if (v->inner) { raw = NULL; break; }
        if (raw) f->state = OWNED;
    } else if (raw) {
        for (BnView *v = raw; v; v = around(v)) if (v->wants & BN_WANTS_POINTER && v->shares) f->ways |= v->touch.ways;
    }
    f->raw = ref(raw);
    f->free = !f->ways;
    tell(f, BN_POINTER_DOWN);
    if (press && (f->state == OWNED || !in_scroller(on))) show_pressed(f, TRUE);
    else if (press) f->late = g_timeout_add(ACTIVE_LATE, on_late, f);
    if (f->state == WAITS && has_menu(on)) {
        int wait = LONG_PRESS;
        g_object_get(gtk_widget_get_settings(bn_window), "gtk-long-press-time", &wait, NULL);
        f->hold = g_timeout_add((guint)CLAMP(wait, 100, 10000), on_hold, f);
    }
    if (f->state == WAITS) zoom_begins(f);
    return FALSE;
}

/* ---- what it does then ---- */

/* The view around `v` that scrolls along with a finger that goes this way, or at least gives a little. */
static BnView *pannable(BnView *v, double dx, double dy) {
    if (fabs(dx) > fabs(dy)) dy = 0; else dx = 0;
    BnView *soft = NULL;
    for (; v; v = around(v)) {
        if (!v->holder) continue;
        if (bn_scroll_way(v, dx, dy)) return v;
        if (!soft && bn_scroll_gives(v, dx, dy)) soft = v;
    }
    return soft;
}

static gboolean is_taken(BnView *pan) {
    for (int i = 0; i < FINGERS; i++) if (fingers[i].key && fingers[i].state == SCROLLS && held(fingers[i].pan) == pan) return TRUE;
    return FALSE;
}

static void begins_to_scroll(Finger *f, BnView *pan, double now) {
    no_press(f);
    claim(f->gesture);
    f->state = SCROLLS;
    f->pan = ref(pan);
    f->caught = (Ref){0, 0};
    f->at = now;
    f->vx = f->vy = 0;
    bn_scroll_pull(pan, 0, 0, 0, 0);
}

static uint8_t way_of(double dx, double dy) { return fabs(dx) > fabs(dy) ? (dx < 0 ? BN_WAY_LEFT : BN_WAY_RIGHT) : dy < 0 ? BN_WAY_UP : BN_WAY_DOWN; }

/* A view that has its fingers for itself may leave those that go one way to what scrolls around it. */
static void may_leave(Finger *f, double now) {
    double dx = f->x - f->from_x, dy = f->y - f->from_y;
    BnView *raw = held(f->raw);
    if (f->given || f->stays || !raw || way_from_start(f) < SLOP) return;
    BnView *pan = raw->touch.leaves & way_of(dx, dy) ? pannable(around(raw), -dx, -dy) : NULL;
    if (!pan || is_taken(pan)) { f->stays = TRUE; return; }
    tell(f, BN_POINTER_CANCEL);
    f->raw = (Ref){0, 0};
    begins_to_scroll(f, pan, now);
}

static void scrolls(Finger *f, double was_x, double was_y, double now);

static void waits(Finger *f, double was_x, double was_y, double now) {
    double dx = f->x - f->from_x, dy = f->y - f->from_y;
    BnView *hit = held(f->hit);
    if (!f->at_once && way_from_start(f) < SLOP) return;
    if (f->at_once) { dx = f->x - was_x; dy = f->y - was_y; }
    if (dx == 0 && dy == 0) return;
    uint8_t way = way_of(dx, dy);
    /* Whose it is will be known soon. */
    if (!f->free && f->ways & way) return;
    /* A field of several lines scrolls by itself. */
    if (hit && hit->edit && way & (BN_WAY_UP | BN_WAY_DOWN) && bn_field_way(hit, -dy)) { no_press(f); f->state = DONE; return; }
    BnView *pan = pannable(hit, -dx, -dy);
    if (!pan) { stop_timer(&f->hold); return; }
    if (is_taken(pan)) { no_press(f); f->state = DONE; return; }
    /* The first points only say that it scrolls. If it went so far before it was free to, it goes on from there. */
    gboolean late = f->at_once || hypot(was_x - f->from_x, was_y - f->from_y) >= SLOP;
    double before = f->at;
    begins_to_scroll(f, pan, now);
    if (late) { f->at = before; scrolls(f, was_x, was_y, now); }
}

static void scrolls(Finger *f, double was_x, double was_y, double now) {
    double dx = was_x - f->x, dy = was_y - f->y, dt = MAX(now - f->at, 1), k = MIN(dt / 40, 1);
    BnView *pan = held(f->pan);
    if (!pan) { f->state = DONE; return; }
    f->vx += (dx / dt - f->vx) * k;
    f->vy += (dy / dt - f->vy) * k;
    bn_scroll_pull(pan, dx, dy, f->vx, f->vy);
}

/* ---- two fingers ---- */

static BnView *zoomable(BnView *v) {
    /* What asks for pinches further in gets them. */
    for (; v && !(v->wants & BN_WANTS_PINCH); v = around(v)) if (bn_zooms(v) && v->how.by_user) return v;
    return NULL;
}

static double span(const Finger *a, const Finger *b) { return MAX(hypot(a->x - b->x, a->y - b->y), 1); }
static graphene_point_t between(const Finger *a, const Finger *b, BnView *v) { return inside(v, (a->x + b->x) / 2, (a->y + b->y) / 2); }

static void zoom_begins(Finger *f) {
    BnView *v = zoomable(held(f->hit));
    if (!v) return;
    for (int i = 0; i < FINGERS; i++) {
        Finger *o = &fingers[i];
        if (!o->key || o == f || (o->state != WAITS && o->state != SCROLLS) || zoomable(held(o->hit)) != v) continue;
        no_press(f);
        no_press(o);
        claim(f->gesture);
        claim(o->gesture);
        f->state = o->state = ZOOMS;
        f->pan = o->pan = ref(v);
        f->caught = o->caught = (Ref){0, 0};
        f->other = i;
        o->other = (int)(f - fingers);
        graphene_point_t p = between(f, o, v);
        pinch.span = span(f, o);
        pinch.zoom = (double)v->zoom;
        pinch.of = bn_content_at(v, (double)p.x, (double)p.y);
        bn_scroll_pull(v, 0, 0, 0, 0);
        return;
    }
}

static void zooms(const Finger *f) {
    const Finger *o = &fingers[f->other];
    BnView *v = held(f->pan);
    if (!v) return;
    graphene_point_t p = between(f, o, v);
    bn_zoom(v, pinch.zoom * span(f, o) / pinch.span, pinch.of, (double)p.x, (double)p.y);
}

/* The one that is left goes on scrolling. */
static void zoom_ends(Finger *f, double now) {
    Finger *o = &fingers[f->other];
    BnView *v = held(f->pan);
    f->state = DONE;
    f->pan = (Ref){0, 0};
    if (!o->key || o->state != ZOOMS) return;
    if (v) begins_to_scroll(o, v, now); else o->state = DONE;
}

/* ---- the end ---- */

static void taps(Finger *f) {
    BnView *press = held(f->press), *hit = held(f->hit);
    if (!hit || held(f->caught)) return;
    graphene_point_t p = press ? inside(press, f->x, f->y) : GRAPHENE_POINT_INIT(0, 0);
    if (press ? !gtk_widget_contains(GTK_WIDGET(press), (double)p.x, (double)p.y) : way_from_start(f) >= SLOP) return;
    GtkWidget *w = GTK_WIDGET(hit), *on;
    if (hit->edit && view_at(f->x, f->y, &on) == hit && on == w) {
        graphene_point_t at = inside(hit, f->x, f->y);
        bn_grab(hit, FALSE);
        bn_field_press(hit, (double)at.x, (double)at.y, FALSE);
        return;
    }
    if (takes_taps(hit) && !f->link) return;
    bn_leave_field(w, hit);
    for (BnView *v = hit; v; v = around(v)) {
        if (v->wants & BN_FOCUSABLE) { bn_grab(v, FALSE); break; }
        if (v == press) break;
    }
    if (!press) return;
    if (f->link) {
        const char *now = bn_link_at(press, (double)p.x, (double)p.y);
        if (now && strcmp(now, f->link) == 0) bn_press_link(press, now);
        return;
    }
    if (!gtk_widget_is_sensitive(GTK_WIDGET(press))) return;
    char text[PLACE_LEN] = "";
    add_number(text, f->x);
    add_number(text, f->y);
    bn_push((BnEvent){.kind = BN_EV_PRESS, .id = press->id, .a = bn_count_clicks(press, 0, f->x, f->y), .b = (double)p.x, .c = (double)p.y, .d = 1 + number(f), .mods = mods_now, .text = text});
}

static void goes_up(Finger *f, int phase, double now) {
    State was = f->state;
    BnView *press = held(f->press), *pan = held(f->pan), *caught = held(f->caught);
    gboolean taps_it = phase == 2 && !f->given && (was == WAITS || was == OWNED);
    if (was == ZOOMS) zoom_ends(f, now);
    if (phase == 2 && was == WAITS && press) {
        /* A short tap is seen, too. */
        graphene_point_t p = inside(press, f->x, f->y);
        if (gtk_widget_contains(GTK_WIDGET(press), (double)p.x, (double)p.y)) show_pressed(f, TRUE);
    }
    tell(f, phase == 2 ? BN_POINTER_UP : BN_POINTER_CANCEL);
    show_pressed(f, FALSE);
    if (was == SCROLLS && pan) {
        gboolean rests = phase == 3 || now - f->at > 60;
        bn_scroll_let_go(pan, rests ? 0 : f->vx, rests ? 0 : f->vy);
    }
    if (caught) bn_scroll_let_go(caught, 0, 0);
    if (taps_it) taps(f);
    stop_timer(&f->late);
    stop_timer(&f->hold);
    let_go(&f->gesture);
    g_free(f->link);
    memset(f, 0, sizeof *f);
    bn_pointer_lifted();
}

gboolean bn_finger(gpointer key, int phase, double x, double y, double now) {
    Finger *f = NULL;
    for (int i = 0; i < FINGERS && !f; i++) if (fingers[i].key == key) f = &fingers[i];
    if (phase == 0) {
        drop_over();
        if (f) goes_up(f, 3, now); /* its end was lost */
        f = NULL;
        for (int i = 0; i < FINGERS && !f; i++) if (!fingers[i].key) f = &fingers[i];
        if (!f) return FALSE;
        f->key = key;
        f->x = f->from_x = x;
        f->y = f->from_y = y;
        f->at = now;
        if (!goes_down(f)) { f->gesture = follow(); return FALSE; }
        return TRUE;
    }
    if (!f) return FALSE;
    if (phase != 1) {
        /* Nothing says where a finger was that the system took away. */
        if (phase == 2) { f->x = x; f->y = y; }
        goes_up(f, phase, now);
        return FALSE;
    }
    double was_x = f->x, was_y = f->y;
    f->x = x;
    f->y = y;
    if (x == was_x && y == was_y) return FALSE;
    tell(f, BN_POINTER_MOVE);
    if (f->state == WAITS) waits(f, was_x, was_y, now);
    else if (f->state == SCROLLS) scrolls(f, was_x, was_y, now);
    else if (f->state == ZOOMS) zooms(f);
    else if (f->state == OWNED) may_leave(f, now);
    f->at = now;
    return FALSE;
}

void bn_finger_given(uint32_t id, uint64_t to) {
    if (!id) { if (to) claim(mouse.gesture); return; }
    Finger *f = id <= FINGERS ? &fingers[id - 1] : NULL;
    if (!f || !f->key) return;
    if (!to) {
        f->free = TRUE;
        if (f->state != OWNED || !f->given) return;
        /* From where it is by now. */
        f->state = WAITS;
        f->given = FALSE;
        f->at_once = TRUE;
        f->from_x = f->x;
        f->from_y = f->y;
        return;
    }
    if (f->state == ZOOMS) zoom_ends(f, bn_now());
    BnView *pan = f->state == SCROLLS ? held(f->pan) : NULL, *caught = held(f->caught);
    if (pan) bn_scroll_let_go(pan, 0, 0);
    if (caught) bn_scroll_let_go(caught, 0, 0);
    no_press(f);
    claim(f->gesture);
    f->pan = f->caught = (Ref){0, 0};
    f->state = OWNED;
    f->given = TRUE;
}

/* ---- the gestures of a touchpad, and the wheel with Ctrl ---- */

static struct { Ref on; double scale, turn, zoom; graphene_point_t of; } pad;

/* Whoever is nearest: a view that asks for pinches, or one that zooms by itself. */
static BnView *pinched(double x, double y, gboolean by_wheel) {
    GtkWidget *hit;
    for (BnView *v = view_at(x, y, &hit); v; v = around(v)) {
        if ((v->wants & BN_WANTS_PINCH && !(v->wants & BN_DISABLED)) || (bn_zooms(v) && v->how.by_user)) return v;
        /* One further in that asks for the wheel gets it with Ctrl, too. */
        if (by_wheel && v->wants & BN_WANTS_WHEEL && !(v->wants & BN_DISABLED)) return NULL;
    }
    return NULL;
}

gboolean bn_pad_pinch(uint32_t phase, double x, double y, double scale, double turn) {
    if (phase == BN_PINCH_START) {
        BnView *v = pinched(x, y, FALSE);
        pad.on = ref(v);
        pad.turn = 0;
        if (!v) return FALSE;
        graphene_point_t p = inside(v, x, y);
        pad.zoom = (double)v->zoom;
        if (v->holder) pad.of = bn_content_at(v, (double)p.x, (double)p.y);
    }
    BnView *v = held(pad.on);
    if (!v) return FALSE;
    graphene_point_t p = inside(v, x, y);
    /* The end does not say how large it was. */
    if (phase == BN_PINCH_START) scale = 1;
    if (phase == BN_PINCH_END || phase == BN_PINCH_CANCEL) scale = pad.scale; else pad.scale = scale;
    pad.turn += turn;
    if (v->wants & BN_WANTS_PINCH) {
        char text[PLACE_LEN] = "";
        add_number(text, x);
        add_number(text, y);
        bn_push((BnEvent){.kind = BN_EV_PINCH, .id = v->id, .code = phase, .a = scale, .b = pad.turn, .c = (double)p.x, .d = (double)p.y, .mods = mods_now, .text = text});
    } else if (phase == BN_PINCH_CANCEL) bn_zoom(v, pad.zoom, pad.of, (double)p.x, (double)p.y);
    else bn_zoom(v, pad.zoom * scale, pad.of, (double)p.x, (double)p.y);
    if (phase == BN_PINCH_END || phase == BN_PINCH_CANCEL) pad.on = (Ref){0, 0};
    return TRUE;
}

void bn_push_wheel(BnView *v, double x, double y, double dx, double dy, gboolean precise) {
    char text[PLACE_LEN] = "";
    graphene_point_t p = inside(v, x, y);
    add_number(text, (double)p.x);
    add_number(text, (double)p.y);
    add_number(text, x);
    add_number(text, y);
    bn_push((BnEvent){.kind = BN_EV_WHEEL, .id = v->id, .a = dx, .b = dy, .c = precise, .mods = mods_now, .text = text});
}

gboolean bn_wheel_zooms(double x, double y, double dx, double dy, gboolean precise) {
    BnView *v = pinched(x, y, TRUE);
    if (!v) return FALSE;
    if (v->wants & BN_WANTS_PINCH) { bn_push_wheel(v, x, y, dx, dy, precise); return TRUE; }
    graphene_point_t p = inside(v, x, y);
    /* As native/touch.blood has it for views that ask for pinches. */
    bn_zoom(v, (double)v->zoom * pow(1.1, -CLAMP(precise ? dy / 48 : dy, -200, 200)), bn_content_at(v, (double)p.x, (double)p.y), (double)p.x, (double)p.y);
    return TRUE;
}

/* ---- where all of it comes from ---- */

graphene_point_t bn_pointer_place(void) { return GRAPHENE_POINT_INIT((float)mouse.x, (float)mouse.y); }

/* The point of an event in the stage. That of a wheel does not say on X11, so it is where the pointer was last. */
static graphene_point_t place_of(GdkEvent *e) {
    double x = 0, y = 0, left, top;
    graphene_point_t at;
    if (!gdk_event_get_position(e, &x, &y) || isnan(x) || isnan(y)) return bn_pointer_place();
    gtk_native_get_surface_transform(GTK_NATIVE(bn_window), &left, &top);
    graphene_point_t p = GRAPHENE_POINT_INIT((float)(x - left), (float)(y - top));
    return gtk_widget_compute_point(bn_window, GTK_WIDGET(bn_stage), &p, &at) ? at : p;
}

/* A pen moves the mouse, but its events say what it is. */
static BnHow how_of(GdkEvent *e) {
    BnHow how = {BN_POINTS_MOUSE, -1, 0, 0};
    GdkDeviceTool *t = gdk_event_get_device_tool(e);
    GdkDeviceToolType kind = t ? gdk_device_tool_get_tool_type(t) : GDK_DEVICE_TOOL_TYPE_UNKNOWN;
    double x;
    if (kind != GDK_DEVICE_TOOL_TYPE_PEN && kind != GDK_DEVICE_TOOL_TYPE_ERASER && kind != GDK_DEVICE_TOOL_TYPE_PENCIL && kind != GDK_DEVICE_TOOL_TYPE_BRUSH && kind != GDK_DEVICE_TOOL_TYPE_AIRBRUSH) return how;
    how.points = kind == GDK_DEVICE_TOOL_TYPE_ERASER ? BN_POINTS_ERASER : BN_POINTS_PEN;
    how.pressure = gdk_event_get_axis(e, GDK_AXIS_PRESSURE, &x) ? (float)CLAMP(x, 0, 1) : 0.5f;
    /* From -1 to 1. */
    if (gdk_event_get_axis(e, GDK_AXIS_XTILT, &x)) how.right = (float)(x * 90);
    if (gdk_event_get_axis(e, GDK_AXIS_YTILT, &x)) how.down = (float)(x * 90);
    return how;
}

/* 0 the main button, 1 the middle one, 2 the secondary one, 3 and 4 those at the side. */
static uint32_t button_of(GdkEvent *e) {
    switch (gdk_button_event_get_button(e)) {
    case 1: return 0;
    case 2: return 1;
    case 3: return 2;
    case 8: return 3;
    case 9: return 4;
    default: return BUTTONS;
    }
}

gboolean bn_pointer_event(GdkEvent *e) {
    GdkEventType t = gdk_event_get_event_type(e);
    if (!bn_stage || gdk_event_get_surface(e) != gtk_native_get_surface(GTK_NATIVE(bn_window))) return FALSE;
    if (t == GDK_GRAB_BROKEN) { bn_pointers_lost(); return FALSE; }
    if (t == GDK_LEAVE_NOTIFY) { mouse.inside = FALSE; return FALSE; }
    gboolean touch = t == GDK_TOUCH_BEGIN || t == GDK_TOUCH_UPDATE || t == GDK_TOUCH_END || t == GDK_TOUCH_CANCEL;
    if (t == GDK_ENTER_NOTIFY) { graphene_point_t p = place_of(e); mouse.x = (double)p.x; mouse.y = (double)p.y; return FALSE; }
    if (!touch && t != GDK_BUTTON_PRESS && t != GDK_BUTTON_RELEASE && t != GDK_MOTION_NOTIFY && t != GDK_SCROLL && t != GDK_TOUCHPAD_PINCH) return FALSE;
    graphene_point_t p = place_of(e);
    double x = (double)p.x, y = (double)p.y, time = gdk_event_get_time(e);
    mods_now = bn_mods_from(gdk_event_get_modifier_state(e));
    if (touch) return bn_finger(gdk_event_get_event_sequence(e), t == GDK_TOUCH_BEGIN ? 0 : t == GDK_TOUCH_UPDATE ? 1 : t == GDK_TOUCH_END ? 2 : 3, x, y, time);
    if (t == GDK_TOUCHPAD_PINCH) {
        GdkTouchpadGesturePhase phase = gdk_touchpad_event_get_gesture_phase(e);
        gboolean moves = phase == GDK_TOUCHPAD_GESTURE_PHASE_UPDATE;
        return bn_pad_pinch(phase == GDK_TOUCHPAD_GESTURE_PHASE_BEGIN ? BN_PINCH_START : moves ? BN_PINCH_MOVE : phase == GDK_TOUCHPAD_GESTURE_PHASE_END ? BN_PINCH_END : BN_PINCH_CANCEL,
            x, y, moves ? gdk_touchpad_event_get_pinch_scale(e) : 1, moves ? gdk_touchpad_event_get_pinch_angle_delta(e) * 180 / G_PI : 0);
    }
    if (t == GDK_SCROLL) {
        if (!(mods_now & BN_CTRL)) return FALSE;
        double dx = 0, dy = 0;
        /* A wheel with fine steps tells of parts of one, under the name of a whole one. */
        gdk_scroll_event_get_deltas(e, &dx, &dy);
        if (dx == 0 && dy == 0) {
            GdkScrollDirection way = gdk_scroll_event_get_direction(e);
            dx = way == GDK_SCROLL_RIGHT ? 1 : way == GDK_SCROLL_LEFT ? -1 : 0;
            dy = way == GDK_SCROLL_DOWN ? 1 : way == GDK_SCROLL_UP ? -1 : 0;
        }
        if (dx == 0 && dy == 0) return FALSE;
        return bn_wheel_zooms(x, y, dx, dy, gdk_scroll_event_get_unit(e) == GDK_SCROLL_UNIT_SURFACE);
    }
    how_now = how_of(e);
    if (t != GDK_BUTTON_RELEASE) check_buttons(gdk_event_get_modifier_state(e));
    if (t == GDK_BUTTON_PRESS) return bn_mouse_down(button_of(e), x, y);
    if (t == GDK_BUTTON_RELEASE) bn_mouse_up(button_of(e), x, y);
    else bn_mouse_move(x, y);
    return FALSE;
}

void bn_pointers_lost(void) {
    for (uint32_t i = 0; i < BUTTONS; i++) if (mouse.down & 1u << i) ends(i, BN_POINTER_CANCEL);
    for (int i = 0; i < FINGERS; i++) if (fingers[i].key) goes_up(&fingers[i], 3, fingers[i].at);
}

void bn_touch_close(void) {
    bn_pointers_lost();
    /* They go with the stage. */
    if (over) g_ptr_array_set_size(over, 0);
    memset(&mouse, 0, sizeof mouse);
    memset(&pad, 0, sizeof pad);
}
