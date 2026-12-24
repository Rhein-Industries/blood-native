// Ported from nsh crates/nsh-core/src/scroll.rs and crates/nsh-platform-linux/src/scroll.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* How views scroll and zoom: by a finger or a touchpad that can pull them past their edges, by the wheel, by
 * GTK's scroll bars, and because the app wants it. GTK's scrolled window clips the content and shows the bars. Its
 * adjustments hold how far it is scrolled, in points as they are shown; what is past an edge is held here. */
#include "gtk_host.h"
#include <math.h>

/* Slower than this, in points per millisecond, nothing runs on, and what runs stops. */
#define LEAST_FLING 0.05
#define FLING_ENDS 0.02
/* The part of its speed that a fling keeps in a millisecond. */
#define USUAL_FLING 0.998
/* What is past an edge comes back within a few times this, in milliseconds. */
#define BACK 100.0
/* A wheel that has not turned for so long is at rest. */
#define WHEEL_RESTS 150.0
enum { SMOOTH = 250, WHEEL_GLIDES = 150 };

static GtkAdjustment *bar_of(BnView *v, gboolean across) {
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(v->inner);
    return across ? gtk_scrolled_window_get_hadjustment(s) : gtk_scrolled_window_get_vadjustment(s);
}

double bn_scroll_at(BnView *v, gboolean across) { return gtk_adjustment_get_value(bar_of(v, across)); }

/* Content that is larger than itself can be moved both ways. */
gboolean bn_scrolls(const BnView *v, gboolean across) { return across ? v->how.x || v->zoom > 1 : v->how.y || v->zoom > 1; }

static double page_of(const BnView *v, gboolean across) {
    const BnSides *b = &v->look.border;
    return MAX(across ? (double)v->frame.w - (double)b->left - (double)b->right : (double)v->frame.h - (double)b->top - (double)b->bottom, 0);
}

static double whole_of(const BnView *v, gboolean across) { return (double)(across ? v->holder->extent_w : v->holder->extent_h) * v->zoom; }

/* How far it can be scrolled. Less than a pixel is the rounding of the frames. */
static double room_of(const BnView *v, gboolean across) {
    double room = bn_scrolls(v, across) ? whole_of(v, across) - page_of(v, across) : 0;
    return room < 0.5 ? 0 : room;
}

/* ---- where it is ---- */

static int putting; /* above 0 while the adjustments are set here */

/* The adjustments learn sizes only at the next layout, so they are given here. */
static void put(BnView *v, double x, double y) {
    double page_w = page_of(v, TRUE), page_h = page_of(v, FALSE);
    putting++;
    gtk_adjustment_configure(bar_of(v, TRUE), CLAMP(x, 0, room_of(v, TRUE)), 0, MAX(whole_of(v, TRUE), page_w), page_w * 0.1, page_w * 0.9, page_w);
    gtk_adjustment_configure(bar_of(v, FALSE), CLAMP(y, 0, room_of(v, FALSE)), 0, MAX(whole_of(v, FALSE), page_h), page_h * 0.1, page_h * 0.9, page_h);
    putting--;
}

static void put_past(BnView *v, double x, double y) {
    if (x == v->past_x && y == v->past_y) return;
    v->past_x = x;
    v->past_y = y;
    gtk_widget_queue_allocate(GTK_WIDGET(v->holder));
    gtk_widget_queue_draw(GTK_WIDGET(v->holder));
}

/* Tells how it is moved: when that changes, and each step while it is past an edge. */
static void say(BnView *v, uint8_t phase) {
    BnMotion *m = &v->move;
    if (phase == BN_SCROLL_REST) m->speed_x = m->speed_y = 0;
    gboolean news = phase != m->told || (phase != BN_SCROLL_REST && (v->past_x != m->told_x || v->past_y != m->told_y));
    if (!(v->wants & BN_WANTS_SCROLL_STATE)) { m->told = BN_SCROLL_REST; return; }
    if (!news) return;
    m->told = phase;
    m->told_x = v->past_x;
    m->told_y = v->past_y;
    bn_push((BnEvent){.kind = BN_EV_SCROLLING, .id = v->id, .code = phase, .a = v->past_x, .b = v->past_y, .c = m->speed_x, .d = m->speed_y});
}

static double goal_of(BnView *v, gboolean across) {
    if (v->move.gliding) return across ? v->move.glide.x : v->move.glide.y;
    return bn_scroll_at(v, across);
}

gboolean bn_scroll_way(BnView *v, double dx, double dy) {
    if (!v->holder || !v->how.by_user) return FALSE;
    double x = goal_of(v, TRUE), y = goal_of(v, FALSE);
    return (dx < 0 && x > 0.5) || (dx > 0 && x < room_of(v, TRUE) - 0.5) || (dy < 0 && y > 0.5) || (dy > 0 && y < room_of(v, FALSE) - 0.5);
}

/* Whether it can be pulled past its edges. */
static gboolean gives(const BnView *v, gboolean across) {
    if (v->how.bounce == 2 || !v->how.by_user) return FALSE;
    return room_of(v, across) > 0 || (v->how.bounce == 1 && (across ? v->how.x : v->how.y));
}
gboolean bn_scroll_gives(BnView *v, double dx, double dy) { return v->holder && ((dx != 0 && gives(v, TRUE)) || (dy != 0 && gives(v, FALSE))); }

/* ---- past the edges ---- */

/* How far content comes that a finger has moved `over` points past an edge of a page `page` long, and back. */
static double rubber(double over, double page) { page = MAX(page, 1); return (1 - 1 / (over * 0.55 / page + 1)) * page; }
static double unrubber(double past, double page) { page = MAX(page, 1); return (1 / (1 - MIN(past / page, 0.99)) - 1) * page / 0.55; }

/* One direction of a move by `d`: where it ends within the room, and how far past that. */
static void pull(BnView *v, gboolean across, double d, double *at, double *past) {
    double page = page_of(v, across), was = across ? v->past_x : v->past_y, room = room_of(v, across);
    double raw = bn_scroll_at(v, across) + (was < 0 ? -unrubber(-was, page) : unrubber(was, page)) + d;
    *at = CLAMP(raw, 0, room);
    double over = raw - *at;
    *past = !gives(v, across) ? 0 : over < 0 ? -rubber(-over, page) : rubber(over, page);
}

/* ---- with time ---- */

static gboolean moves(const BnView *v) { return v->move.gliding || v->move.flinging || v->move.back[0] || v->move.back[1] || v->move.rests_at > 0; }

static void stop(BnView *v) {
    BnMotion *m = &v->move;
    m->gliding = m->flinging = m->back[0] = m->back[1] = FALSE;
    m->rests_at = 0;
}

static gboolean can_move(BnView *v) {
    gboolean on = TRUE;
    g_object_get(gtk_widget_get_settings(GTK_WIDGET(v)), "gtk-enable-animations", &on, NULL);
    return on && gtk_widget_get_mapped(GTK_WIDGET(v)) && gtk_widget_get_frame_clock(GTK_WIDGET(v));
}

static void show_zoom(BnView *v, float zoom) {
    if (zoom == v->zoom) return;
    gboolean across = bn_scrolls(v, TRUE), down = bn_scrolls(v, FALSE);
    v->zoom = zoom;
    if (across != bn_scrolls(v, TRUE) || down != bn_scrolls(v, FALSE)) bn_update_bars(v);
    gtk_widget_queue_resize(GTK_WIDGET(v->holder));
    gtk_widget_queue_draw(GTK_WIDGET(v->holder));
    bn_push((BnEvent){.kind = BN_EV_ZOOMED, .id = v->id, .a = (double)zoom});
}

/* Comes back from past an edge, on a spring that does not swing. */
static void come_back(BnView *v, int k, double speed, double now) {
    BnMotion *m = &v->move;
    m->back[k] = TRUE;
    m->back_from[k] = k ? v->past_y : v->past_x;
    m->back_v[k] = speed;
    m->back_since[k] = now;
}

/* The way of a fling along one direction, up to an edge, where what is left of it goes past that. */
static double run(BnView *v, int k, double by, double *speed, double now) {
    double room = room_of(v, !k), to = bn_scroll_at(v, !k) + by;
    if (to >= 0 && to <= room) return to;
    if (gives(v, !k) && fabs(*speed) > 0.1) come_back(v, k, *speed, now);
    *speed = 0;
    return CLAMP(to, 0, room);
}

void bn_scroll_step(BnView *v, double now) {
    BnMotion *m = &v->move;
    double x = bn_scroll_at(v, TRUE), y = bn_scroll_at(v, FALSE), px = v->past_x, py = v->past_y;
    if (m->gliding) {
        BnGlide g = m->glide;
        double t = CLAMP((now - g.since) / g.ms, 0, 1), k = 1 - pow(1 - t, 3);
        if (t >= 1) m->gliding = FALSE;
        show_zoom(v, t >= 1 ? g.zoom : g.from_zoom + (g.zoom - g.from_zoom) * (float)k);
        put(v, g.from_x + (g.x - g.from_x) * k, g.from_y + (g.y - g.from_y) * k);
    }
    if (m->flinging) {
        double dt = CLAMP(now - m->last, 0, 50), keep = v->how.fling > 0 && v->how.fling < 1 ? (double)v->how.fling : USUAL_FLING;
        /* The way that is left of a speed that shrinks all the time. */
        double left = pow(keep, dt), way = (left - 1) / log(keep), to_x = run(v, 0, m->vx * way, &m->vx, now), to_y = run(v, 1, m->vy * way, &m->vy, now);
        put(v, to_x, to_y);
        m->vx *= left;
        m->vy *= left;
        if (hypot(m->vx, m->vy) < FLING_ENDS) m->flinging = FALSE;
    }
    double past[2] = {v->past_x, v->past_y};
    for (int k = 0; k < 2; k++) {
        if (!m->back[k]) continue;
        double t = MAX(now - m->back_since[k], 0), at = (m->back_from[k] + (m->back_v[k] + m->back_from[k] / BACK) * t) * exp(-t / BACK), most = page_of(v, !k) / 2;
        past[k] = CLAMP(at, -most, most);
        if (t > 3 * BACK && fabs(at) < 0.3) { past[k] = 0; m->back[k] = FALSE; }
    }
    put_past(v, past[0], past[1]);
    if (m->rests_at > 0 && now >= m->rests_at) m->rests_at = 0;
    if (m->rests_at == 0) {
        double dt = MAX(now - m->last, 1);
        if (m->gliding) {
            m->speed_x = (bn_scroll_at(v, TRUE) + v->past_x - x - px) * 1000 / dt;
            m->speed_y = (bn_scroll_at(v, FALSE) + v->past_y - y - py) * 1000 / dt;
        } else { m->speed_x = m->vx * 1000; m->speed_y = m->vy * 1000; }
        say(v, moves(v) ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
    }
    m->last = now;
}

static gboolean on_tick(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)clock, (void)data;
    BnView *v = BN_VIEW(w);
    bn_scroll_step(v, bn_now());
    if (moves(v)) return G_SOURCE_CONTINUE;
    v->glide = 0;
    return G_SOURCE_REMOVE;
}

static void go_on(BnView *v) { if (moves(v) && !v->glide) v->glide = gtk_widget_add_tick_callback(GTK_WIDGET(v), on_tick, NULL, NULL); }

/* ---- what the user does ---- */

void bn_scroll_pull(BnView *v, double dx, double dy, double vx, double vy) {
    double x, y, px, py;
    stop(v);
    pull(v, TRUE, dx, &x, &px);
    pull(v, FALSE, dy, &y, &py);
    put_past(v, px, py);
    put(v, x, y);
    v->move.speed_x = vx * 1000;
    v->move.speed_y = vy * 1000;
    say(v, BN_SCROLL_DRAG);
}

void bn_scroll_let_go(BnView *v, double vx, double vy) {
    BnMotion *m = &v->move;
    double now = bn_now();
    stop(v);
    if (!can_move(v)) {
        put_past(v, 0, 0);
        say(v, BN_SCROLL_REST);
        return;
    }
    if (v->past_x != 0) { come_back(v, 0, vx, now); vx = 0; }
    if (v->past_y != 0) { come_back(v, 1, vy, now); vy = 0; }
    m->vx = m->vy = 0;
    m->last = now;
    if (hypot(vx, vy) > LEAST_FLING && bn_scroll_way(v, vx, vy)) { m->flinging = TRUE; m->vx = vx; m->vy = vy; }
    go_on(v);
    say(v, moves(v) ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
}

gboolean bn_scroll_catch(BnView *v) {
    gboolean ran = v->move.flinging;
    if (!ran && !v->move.back[0] && !v->move.back[1]) return FALSE;
    stop(v);
    if (v->past_x == 0 && v->past_y == 0) say(v, BN_SCROLL_REST);
    return ran;
}

/* A wheel and a scroll bar have no end that anybody hears of. They count as over a moment after the last step. */
static void note_steps(BnView *v, double was_x, double was_y) {
    BnMotion *m = &v->move;
    if (!(v->wants & BN_WANTS_SCROLL_STATE)) return;
    double now = bn_now(), dt = m->told == BN_SCROLL_DRAG ? MAX(now - m->last, 1) : 16;
    m->speed_x = (bn_scroll_at(v, TRUE) - was_x) * 1000 / dt;
    m->speed_y = (bn_scroll_at(v, FALSE) - was_y) * 1000 / dt;
    m->last = now;
    m->rests_at = now + WHEEL_RESTS;
    say(v, BN_SCROLL_DRAG);
    go_on(v);
}

void bn_scroll_wheel(BnView *v, double dx, double dy) {
    /* As far as GtkScrolledWindow goes for a step, or as the app says. */
    double by_x = dx * (v->how.wheel > 0 ? (double)v->how.wheel : pow(page_of(v, TRUE), 2.0 / 3)), by_y = dy * (v->how.wheel > 0 ? (double)v->how.wheel : pow(page_of(v, FALSE), 2.0 / 3));
    double x = goal_of(v, TRUE) + by_x, y = goal_of(v, FALSE) + by_y;
    if (v->how.smooth_wheel) { bn_scroll_to(v, x, y, WHEEL_GLIDES); return; }
    double was_x = bn_scroll_at(v, TRUE), was_y = bn_scroll_at(v, FALSE);
    stop(v);
    put_past(v, 0, 0);
    put(v, x, y);
    note_steps(v, was_x, was_y);
}

/* GTK's scroll bar, or a layout with less room. */
static void on_scrolled(GtkAdjustment *a, gpointer data) {
    (void)a;
    BnView *v = data;
    if (!putting && bn_mouse_is_down()) {
        stop(v);
        put_past(v, 0, 0);
        note_steps(v, bn_scroll_at(v, TRUE), bn_scroll_at(v, FALSE));
    }
    /* Other children show now. */
    gtk_widget_queue_draw(GTK_WIDGET(v->holder));
    bn_view_look_again(v->holder);
    bn_view_hold(v->holder);
    if (v->wants & BN_WANTS_SCROLL) bn_push((BnEvent){.kind = BN_EV_SCROLL, .id = v->id, .a = bn_scroll_at(v, TRUE), .b = bn_scroll_at(v, FALSE)});
}

/* So may they when there is more or less room, which moves nothing. */
static void on_room(GtkAdjustment *a, gpointer data) {
    (void)a;
    gtk_widget_queue_draw(GTK_WIDGET(((BnView *)data)->holder));
    bn_view_hold(((BnView *)data)->holder);
}

/* ---- what the app wants ---- */

/* Goes there in `ms` milliseconds, or at once. */
static void glide(BnView *v, double x, double y, float zoom, double ms) {
    stop(v);
    put_past(v, 0, 0);
    float was = v->zoom;
    if (ms <= 0 || !can_move(v)) {
        show_zoom(v, zoom);
        put(v, x, y);
        say(v, BN_SCROLL_REST);
        return;
    }
    v->zoom = zoom;
    x = CLAMP(x, 0, room_of(v, TRUE));
    y = CLAMP(y, 0, room_of(v, FALSE));
    v->zoom = was;
    double from_x = bn_scroll_at(v, TRUE), from_y = bn_scroll_at(v, FALSE), now = bn_now();
    v->move.glide = (BnGlide){from_x, from_y, x, y, now, ms, was, zoom};
    v->move.gliding = x != from_x || y != from_y || zoom != was;
    v->move.last = now;
    go_on(v);
    say(v, v->move.gliding ? BN_SCROLL_GLIDE : BN_SCROLL_REST);
}

void bn_scroll_to(BnView *v, double x, double y, double ms) { if (v->holder) glide(v, x, y, v->zoom, ms); }

/* ---- zoom ---- */

gboolean bn_zooms(const BnView *v) { return v->holder && v->how.zoom_max > v->how.zoom_min; }

graphene_point_t bn_content_at(BnView *v, double x, double y) {
    double left = (double)v->look.border.left, top = (double)v->look.border.top, k = (double)v->zoom;
    return GRAPHENE_POINT_INIT((float)((bn_scroll_at(v, TRUE) + v->past_x + x - left) / k), (float)((bn_scroll_at(v, FALSE) + v->past_y + y - top) / k));
}

static float zoom_within(const BnView *v, double zoom) { return CLAMP((float)zoom, v->how.zoom_min, v->how.zoom_max); }

void bn_zoom(BnView *v, double zoom, graphene_point_t of, double x, double y) {
    float to = zoom_within(v, zoom);
    glide(v, (double)(of.x * to) - x + (double)v->look.border.left, (double)(of.y * to) - y + (double)v->look.border.top, to, 0);
}

void bn_zoom_to(BnView *v, float zoom, double x, double y, gboolean smooth) { if (v->holder) glide(v, x, y, zoom_within(v, (double)zoom), smooth ? SMOOTH : 0); }

/* ---- showing something ---- */

/* Where to scroll so that `at` to `at + size` shows, moving as little as possible. */
static double shown_at(double scroll, double page, double at, double size) {
    if (at >= scroll && at + size <= scroll + page) return scroll;
    if (at <= scroll && at + size >= scroll + page) return scroll;
    gboolean to_start = (at < scroll) == (size <= page);
    return to_start ? at : at + size - page;
}

void bn_reveal(BnView *v) {
    double x = 0, y = 0, w = (double)v->frame.w, h = (double)v->frame.h;
    for (BnView *at = v; at; at = at->parent_id ? bn_find(at->parent_id) : NULL) {
        if (at->holder && at != v) {
            double k = (double)at->zoom;
            x = (x - (double)at->look.border.left) * k;
            y = (y - (double)at->look.border.top) * k;
            w *= k;
            h *= k;
            bn_scroll_to(at, shown_at(bn_scroll_at(at, TRUE), page_of(at, TRUE), x, w), shown_at(bn_scroll_at(at, FALSE), page_of(at, FALSE), y, h), 0);
            x += (double)at->look.border.left - bn_scroll_at(at, TRUE);
            y += (double)at->look.border.top - bn_scroll_at(at, FALSE);
        }
        x += (double)at->frame.x;
        y += (double)at->frame.y;
    }
}

/* ---- what the app says of it ---- */

/* Keeps a bar of GTK's away from the edges, and from the user if only the app scrolls. */
static void set_bar(GtkWidget *bar, const BnScroll *s) {
    const BnSides *b = &s->bar_inset;
    if (!bar) return;
    gtk_widget_set_can_target(bar, s->by_user);
    gtk_widget_set_margin_top(bar, (int)lroundf(CLAMP(b->top, 0, 10000)));
    gtk_widget_set_margin_bottom(bar, (int)lroundf(CLAMP(b->bottom, 0, 10000)));
    gboolean rtl = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
    gtk_widget_set_margin_start(bar, (int)lroundf(CLAMP(rtl ? b->right : b->left, 0, 10000)));
    gtk_widget_set_margin_end(bar, (int)lroundf(CLAMP(rtl ? b->left : b->right, 0, 10000)));
}

void bn_scroll_set(BnView *v, BnIn *in) {
    BnScroll s = bn_scroll(in);
    if (in->bad) {
        /* Only the first three were sent. */
        BnIn again = {v->content, v->content + v->content_len, 0};
        memset(&s, 0, sizeof s);
        s.x = bn_u8(&again); s.y = bn_u8(&again); s.bars = bn_u8(&again);
        s.by_user = 1;
        s.zoom_min = s.zoom_max = 1;
    }
    if (!(s.zoom_min > 0.01f)) s.zoom_min = 0.01f;
    s.zoom_min = MIN(s.zoom_min, 100);
    s.zoom_max = CLAMP(s.zoom_max, s.zoom_min, 100);
    v->how = s;
    set_bar(gtk_scrolled_window_get_hscrollbar(GTK_SCROLLED_WINDOW(v->inner)), &s);
    set_bar(gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(v->inner)), &s);
    bn_update_bars(v);
    /* One that the user can no longer zoom goes back to where nobody could get it from. */
    if (v->zoom < s.zoom_min || v->zoom > s.zoom_max) bn_zoom(v, (double)v->zoom, bn_content_at(v, (double)v->look.border.left, (double)v->look.border.top), (double)v->look.border.left, (double)v->look.border.top);
    gtk_widget_queue_resize(GTK_WIDGET(v->holder));
}

void bn_scroll_make(BnView *v) {
    v->holder = g_object_new(BN_TYPE_VIEW, "accessible-role", GTK_ACCESSIBLE_ROLE_GENERIC, NULL);
    v->holder->is_holder = TRUE;
    v->zoom = 1;
    v->how = (BnScroll){.y = 1, .bars = 1, .by_user = 1, .zoom_min = 1, .zoom_max = 1};
    GtkScrolledWindow *s = GTK_SCROLLED_WINDOW(gtk_scrolled_window_new());
    gtk_scrolled_window_set_child(s, GTK_WIDGET(v->holder));
    /* Fingers and flings are followed here, as GTK would neither tell of them nor wait for the app. */
    gtk_scrolled_window_set_kinetic_scrolling(s, FALSE);
    /* A press on something half in view must not move it away; for the keyboard the core asks. */
    gtk_viewport_set_scroll_to_focus(GTK_VIEWPORT(gtk_scrolled_window_get_child(s)), FALSE);
    bn_watch_scroller(v, GTK_WIDGET(s));
    bn_view_set_inner(v, GTK_WIDGET(s));
    for (int across = 0; across < 2; across++) {
        g_signal_connect(bar_of(v, across), "value-changed", G_CALLBACK(on_scrolled), v);
        g_signal_connect(bar_of(v, across), "changed", G_CALLBACK(on_room), v);
    }
}

/* Nothing of it is heard from here on. */
void bn_scroll_goes(BnView *v) {
    if (v->glide) gtk_widget_remove_tick_callback(GTK_WIDGET(v), v->glide);
    v->glide = 0;
    if (!v->holder || !v->inner) return;
    g_signal_handlers_disconnect_by_data(bar_of(v, TRUE), v);
    g_signal_handlers_disconnect_by_data(bar_of(v, FALSE), v);
}
