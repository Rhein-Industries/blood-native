// Ported from nsh crates/nsh-platform-ios/src/{surface,mount,animation,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* UIKit host: what is between UIKit and the app. Events wait in a queue, and the app works them off
 * as soon as the main loop is free; what it answers changes the views at once. uikit_controller.m
 * starts all this, and uikit_view.m says what a view is. */
#import "uikit_host.h"
#include "../../system/host/system_host.h"
#include <math.h>
#include <stdatomic.h>
#include <time.h>

BNView *bn_stage;
BOOL bn_applying, bn_as_user;
static NSMutableDictionary<NSNumber *, BNView *> *views;
static uint64_t births;
static double fonts = 1;    /* another number once the system's fonts changed */
static double keyboard, keyboard_ms; /* how much of the stage it covers, and how long it takes to get there */
static NSInteger keyboard_curve;
static BOOL in_front, resting;

static uint64_t app;        /* 0 until it has started */
static BOOL started, over;  /* it has started at all; it has ended itself */
static NSData *kept;        /* what bn_keep was given */

BNView *bn_find(uint64_t id) { return views[@(id)]; }

NSString *bn_string(BnStr s) { return [[NSString alloc] initWithBytes:s.p length:s.len encoding:NSUTF8StringEncoding] ?: @""; }

double bn_now(void) {
    static double begun;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    double now = (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6;
    if (begun == 0) begun = now;
    return now - begun;
}

double bn_scale(void) {
    double s = bn_stage.traitCollection.displayScale;
    return s > 0 ? s : 2;
}

BOOL bn_may_move(void) { return !UIAccessibilityIsReduceMotionEnabled(); }
BOOL bn_is_rtl(void) { return bn_stage.effectiveUserInterfaceLayoutDirection == UIUserInterfaceLayoutDirectionRightToLeft; }

/* ---- the queue ---- */

@interface BNQueued : NSObject {
@public
    BnEvent ev; /* its text is in `text` */
    NSData *text;
    double time;
    uint64_t born; /* of the view that it is about, or 0 */
}
@end
@implementation BNQueued
@end

static NSData *encode(const BnEvent *e, NSData *text, double time);
static NSMutableArray<BNQueued *> *events;
static uint64_t first; /* BN_NEW_VIEWS until the app has heard of the new stage */
static BOOL env_due;   /* the app has to hear of its place again, whether that is news or not */

/* Only the last of these matters while the app has not looked yet. */
static BOOL replaces(const BnEvent *a, const BnEvent *b) {
    if (a->kind != b->kind || a->id != b->id || a->apart) return NO;
    uint32_t phase = a->code & 0xff;
    switch (a->kind) {
    /* Each finger has steps of its own. */
    case BN_EV_POINTER: return a->code == b->code && a->d == b->d && (phase == BN_POINTER_MOVE || phase == BN_POINTER_HOVER);
    case BN_EV_PINCH: return a->code == b->code && phase == BN_PINCH_MOVE;
    case BN_EV_SCROLLING: return a->code == b->code;
    case BN_EV_SCROLL: case BN_EV_ENV: case BN_EV_FRAME: case BN_EV_TEXT: case BN_EV_NUMBER: case BN_EV_SELECT: case BN_EV_OFFER: case BN_EV_CARET: case BN_EV_COMPOSING: case BN_EV_ZOOMED: return YES;
    default: return NO;
    }
}

/* What only the user can bring about. UIKit reports some changes of the app the same way. */
static BOOL is_users(uint8_t kind) {
    return kind == BN_EV_TEXT || kind == BN_EV_SELECT || kind == BN_EV_NUMBER || kind == BN_EV_TOGGLE || kind == BN_EV_PRESS || kind == BN_EV_SUBMIT;
}

static BOOL called; /* bn_run is on its way */

static void call_soon(void) {
    if (called) return;
    called = YES;
    dispatch_async(dispatch_get_main_queue(), ^{ called = NO; bn_run(); });
}

/* From any thread, so not through `called`. */
void bn_wake(void) {
    static atomic_flag asked = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&asked)) return;
    dispatch_async(dispatch_get_main_queue(), ^{ atomic_flag_clear(&asked); bn_run(); });
}

void bn_push(BnEvent ev) {
    if (!bn_stage || over || (bn_applying && !bn_as_user && is_users(ev.kind))) return;
    if (!events) events = [NSMutableArray array];
    BNView *v = ev.id > BN_NEW_VIEWS ? bn_find(ev.id) : nil;
    uint64_t born = v ? v->born : 0;
    BNQueued *q = events.lastObject;
    if (!q || q->born != born || !replaces(&q->ev, &ev)) {
        q = [BNQueued new];
        [events addObject:q];
    }
    q->ev = ev;
    q->ev.text = NULL;
    q->text = ev.text ? [NSData dataWithBytes:ev.text length:strlen(ev.text)] : nil;
    q->time = bn_now();
    q->born = born;
    call_soon();
}

void bn_say(BNView *v, BnEvent ev) {
    if (!v || v->silent || bn_find(v->nid) != v) return;
    ev.id = v->nid;
    bn_push(ev);
}

BOOL bn_is_waiting(BNView *v, uint8_t kind) {
    for (BNQueued *q in events) if (q->ev.kind == kind && q->born == v->born) return YES;
    return NO;
}

static NSData *encode(const BnEvent *e, NSData *text, double time) {
    uint32_t len = (uint32_t)text.length;
    NSMutableData *out = [NSMutableData dataWithCapacity:BN_EVENT_HEAD + len];
    const struct { const void *p; size_t n; } parts[] = {{&e->kind, 1}, {&e->id, 8}, {&time, 8}, {&e->a, 8}, {&e->b, 8}, {&e->c, 8}, {&e->d, 8}, {&e->mods, 4}, {&e->code, 4}, {&len, 4}, {text.bytes, len}};
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) if (parts[i].n) [out appendBytes:parts[i].p length:parts[i].n];
    return out;
}

/* The next event as bytes, or nil. One from a view that is gone is passed over, also if another view
 * has its id by now. */
static NSData *take(void) {
    while (events.count) {
        BNQueued *q = events.firstObject;
        [events removeObjectAtIndex:0];
        const BnEvent *e = &q->ev;
        BNView *v = q->born ? bn_find(e->id) : nil;
        if (q->born && (!v || v->born != q->born)) continue;
        if (e->kind == BN_EV_ENV) first = 0;
        return encode(e, q->text, q->time);
    }
    return nil;
}

/* ---- the app ---- */

static BOOL stepping;
static NSTimer *alarm_clock;
static void clear_stage(void);

/* Why the last call of the library failed, or nil if it did not. */
static NSString *failure(void) {
    int32_t code = blood_last_trap_code();
    if (!code) return nil;
    const char *why = blood_last_trap_msg();
    return [NSString stringWithFormat:@"%s (%d)", why && *why ? why : "It gave no reason", code];
}

/* What the app shows would answer nobody any more. Ending here leaves a report with the reason. */
static void give_up_on(NSString *why) { [NSException raise:@"BNAppFailed" format:@"The app failed: %@", why]; }

static double call(NSData *event) {
    static const uint8_t none[1];
    return bn_app_step(app, event.length ? event.bytes : none, event.length, bn_now());
}

/* Lets an app that failed go on as it was before, on an empty stage. See BN_EV_FAILED. */
static double recover(NSString *why) {
    NSLog(@"The app failed and goes on as it was before: %@", why);
    clear_stage();
    bn_asked_as_noted();
    double wait = call(encode(&(BnEvent){.kind = BN_EV_FAILED}, [why dataUsingEncoding:NSUTF8StringEncoding], bn_now()));
    if (failure() || wait == BN_OVER) give_up_on(why);
    /* If it failed over one of these, it has yet to hear of them. The stage is not empty any more by then,
     * so none of them may say so. */
    first = 0;
    for (BNQueued *q in events) if (!q->born && q->ev.id == BN_NEW_VIEWS && (q->ev.kind == BN_EV_ENV || q->ev.kind == BN_EV_LOCALE)) q->ev.id = 0;
    bn_push_language();
    env_due = YES;
    bn_push_env();
    bn_forget_facts();
    bn_push_clock();
    return wait;
}

static void step(NSData *event) {
    stepping = YES;
    bn_note_asked();
    double wait = call(event);
    NSString *why = failure();
    if (why) wait = recover(why);
    stepping = NO;
    [alarm_clock invalidate];
    alarm_clock = nil;
    if (wait < 0 || over) return;
    alarm_clock = [NSTimer timerWithTimeInterval:MAX(wait, 1) / 1000 repeats:NO block:^(NSTimer *t) {
        if (t != alarm_clock) return;
        alarm_clock = nil;
        bn_run();
    }];
    [NSRunLoop.mainRunLoop addTimer:alarm_clock forMode:NSRunLoopCommonModes];
}

/* Brings views up to date that changed while an event was handled. */
static void tidy(void) {
    bn_edits_settle();
    bn_view_flush();
    bn_settle();
    bn_focus_settle();
    bn_view_flush();
    bn_soften_edges();
    bn_keyboard_follows();
}

/* UIKit calls back in the middle of what the app changes, so this may be asked for while it runs:
 * the rest comes with the next turn of the main loop then. */
void bn_run(void) {
    if (!app || over || !bn_stage) return;
    if (stepping) { call_soon(); return; }
    @autoreleasepool {
        tidy();
        /* What the answers lead to waits for the next turn, so that nothing can go round forever. */
        NSUInteger most = events.count;
        NSData *e = take();
        if (!e) step(nil);
        for (NSUInteger i = 1; e && !over; e = i++ < most ? take() : nil) step(e);
        tidy();
        if (events.count) call_soon();
    }
}

static void start(NSData *saved) {
    static const uint8_t none[1];
    started = YES;
    app = bn_app_start(saved.length ? saved.bytes : none, saved.length);
    NSString *why = failure();
    if (why) give_up_on(why);
}

void bn_keep(const uint8_t *state, size_t len) { kept = [NSData dataWithBytes:state length:len]; }

NSData *bn_saved(void) {
    kept = nil;
    if (app && !over && !stepping) {
        bn_note_asked();
        bn_app_save(app);
        NSString *why = failure();
        if (why) {
            stepping = YES;
            recover(why);
            stepping = NO;
        }
    }
    return kept;
}

/* The app hears of it now, as there is no other turn of the loop. */
void bn_leave_asked(uint32_t code) {
    if (!app || over || !bn_stage) return;
    bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = code});
    bn_run();
}

/* iOS has no way for an app to end itself, and takes one that does for one that failed. What the app
 * shows last stays and answers nothing, until the user leaves it and comes back: then it begins anew. */
void bn_quit(void) {
    over = YES;
    /* After what the app asked for last. */
    dispatch_async(dispatch_get_main_queue(), ^{ bn_sys_stop(); });
}

/* ---- frames ---- */

static NSMutableOrderedSet<BNView *> *moving;
static BOOL frame_wanted;

/* Runs with the display while something moves, and stands still otherwise. */
@interface BNClock : NSObject {
@public
    CADisplayLink *link;
}
@end
@implementation BNClock
- (void)start {
    if (link || resting) return;
    link = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick:)];
    [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}
- (void)stop {
    [link invalidate];
    link = nil;
}
- (void)tick:(CADisplayLink *)sender {
    (void)sender;
    double now = bn_now();
    for (BNView *v in moving.array.copy) {
        BOOL eases = bn_view_step(v, now), glides = bn_glide_step(v, now);
        if (!eases && !glides) [moving removeObject:v];
    }
    bn_view_flush();
    if (frame_wanted) {
        frame_wanted = NO;
        bn_push((BnEvent){.kind = BN_EV_FRAME});
        /* Not with the next turn of the loop, which this frame would miss. */
        bn_run();
    } else if (!moving.count) {
        [self stop];
    }
}
@end

static BNClock *beat;

static void go(void) {
    if (!beat) beat = [BNClock new];
    [beat start];
}

void bn_move(BNView *v) {
    if (!moving) moving = [NSMutableOrderedSet orderedSet];
    [moving addObject:v];
    go();
}

void bn_want_frame(void) {
    if (!bn_stage) return;
    frame_wanted = YES;
    go();
}

void bn_rest(BOOL on) {
    resting = on;
    if (on) [beat stop]; else if (moving.count || frame_wanted) go();
}

/* ---- surroundings ---- */

void bn_push_env(void) {
    static BnEvent last;
    static NSString *last_edges;
    CGSize s = bn_stage.bounds.size;
    /* Outside of a window nobody knows yet what the notch takes. */
    if (!bn_stage.window || s.width < 1 || s.height < 1) return;
    UITraitCollection *t = bn_stage.traitCollection;
    uint32_t flags = BN_ENV_APPLE | BN_ENV_TOUCH | BN_ENV_CORE_KEYS;
    if (t.userInterfaceStyle == UIUserInterfaceStyleDark) flags |= BN_ENV_DARK;
    if (!bn_may_move()) flags |= BN_ENV_LESS_MOTION;
    if (t.accessibilityContrast == UIAccessibilityContrastHigh) flags |= BN_ENV_CONTRAST;
    if (bn_is_rtl()) flags |= BN_ENV_RTL;
    if (in_front) flags |= BN_ENV_ACTIVE;
    UIEdgeInsets e = bn_safe_area();
    /* What moves with the keyboard inside of UIKit's animation needs none of these. They are for what the app eases by
     * itself. The curve of the keyboard has a number but no name in UIKit, so its own is only near. */
    static const float curves[][4] = {{0.42f, 0, 0.58f, 1}, {0.42f, 0, 1, 1}, {0, 0, 0.58f, 1}, {0, 0, 1, 1}, {0.38f, 0.7f, 0.125f, 1}};
    const float *c = curves[keyboard_curve >= 0 && keyboard_curve < 4 ? keyboard_curve : 4];
    NSString *edges = [NSString stringWithFormat:@"%g\x1f%g\x1f%g\x1f%g\x1f%g\x1f%d\x1f%d\x1f%d\x1f%g\x1f%g\x1f%g\x1f%g\x1f%g", e.top, e.right, e.bottom, e.left, keyboard, 0, 0, 0, keyboard_ms, c[0], c[1], c[2], c[3]];
    BnEvent now = {.kind = BN_EV_ENV, .id = first, .a = s.width, .b = s.height, .c = bn_scale(), .d = fonts, .mods = flags, .code = BN_OS_IOS, .text = edges.UTF8String};
    if (!first && !env_due && now.a == last.a && now.b == last.b && now.c == last.c && now.d == last.d && now.mods == last.mods && [edges isEqual:last_edges]) return;
    env_due = NO;
    last = now;
    last_edges = edges;
    /* First, so that the first page is laid out with them. */
    bn_push_facts();
    bn_push(now);
}

void bn_push_language(void) {
    NSString *language = NSLocale.preferredLanguages.firstObject;
    if (language) bn_push((BnEvent){.kind = BN_EV_LOCALE, .id = first, .text = language.UTF8String});
}

void bn_set_active(BOOL on) {
    in_front = on;
    if (on && over && bn_stage) { bn_begin(bn_stage.superview, nil); return; }
    if (!on) bn_let_go();
    bn_push_env();
}

void bn_set_keyboard(double height, double ms, NSInteger curve) {
    keyboard = height;
    keyboard_ms = ms;
    keyboard_curve = curve;
    bn_push_env();
}

double bn_keyboard(void) { return keyboard; }

/* Texts start on the side that the system's language does, and fields as well. */
static void read_again(BOOL fields) {
    for (BNView *v in views.allValues) {
        if (v->text) bn_view_set_content(v, v->content);
        else if (fields && v->edit) bn_dress_again(v);
    }
}

/* The system's colors, its direction, or the size of a pixel, are not what they were. */
void bn_surroundings_changed(void) {
    static BOOL rtl;
    if (rtl != bn_is_rtl()) { rtl = !rtl; read_again(YES); }
    for (BNView *v in views.allValues) bn_view_change(v, YES);
    bn_push_env();
}

/* UIKit's own views were given theirs, the others look them up. */
void bn_words_changed(void) { for (BNView *v in views.allValues) if (v->kind == BN_KIND_CONTROL) bn_speak(v); }

void bn_fonts_changed(void) {
    fonts++;
    bn_forget_fonts();
    bn_push_facts();
    bn_forget_controls();
    read_again(NO);
    bn_push_env();
}

/* ---- the stage ---- */

void bn_begin(UIView *in, NSData *saved) {
    bn_close_stage();
    if (over) {
        bn_app_stop(app);
        app = 0;
        started = over = NO;
        bn_forget_facts();
        bn_nothing_asked();
        bn_want_back(NO);
        bn_take_no_keys();
    }
    views = [NSMutableDictionary dictionary];
    [events removeAllObjects];
    keyboard = keyboard_ms = 0;
    first = BN_NEW_VIEWS;
    BNStage *stage = [[BNStage alloc] initWithFrame:in.bounds];
    stage.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    bn_attach_touch(stage);
    bn_stage = stage;
    bn_watch_fold(stage);
    bn_keyboard_covers(0);
    if (!started) start(saved);
    /* Before the first size, with which the app lays out its first page. */
    bn_push_language();
    [in addSubview:stage];
    bn_push_clock();
    bn_push_env();
}

static void remove_view(BNView *v);

static void clear_stage(void) {
    bn_let_go();
    bn_blur();
    for (BNView *v in bn_children(bn_stage)) remove_view(v);
    [beat stop];
    frame_wanted = NO;
    [moving removeAllObjects];
}

void bn_close_stage(void) {
    if (!bn_stage) return;
    clear_stage();
    [alarm_clock invalidate];
    alarm_clock = nil;
    [bn_stage removeFromSuperview];
    bn_stage = nil;
    views = nil;
    [events removeAllObjects];
}

/* ---- changes ---- */

/* Deeper trees than this are refused: UIKit goes through them by recursion. */
enum { MOST_DEEP = 500 };

static UIView *nest_of(BNView *v) { return v->up ? bn_nest(v->up) : bn_stage; }

/* Whether the view with the id `after` lies in `nest`, or none is meant. */
static BOOL is_in(uint64_t after, UIView *nest) { return !after || bn_find(after).superview == nest; }

static void insert(BNView *v, uint64_t after) {
    BNView *s = after ? bn_find(after) : nil;
    UIView *nest = nest_of(v);
    if (s) [nest insertSubview:v aboveSubview:s]; else [nest insertSubview:v atIndex:0];
}

/* A view that is taken out loses the focus inside it, and what is being typed there. Inside of its
 * parent UIKit moves a view without taking it out. */
static void move_view(BNView *v, uint64_t after) {
    if (after != v->nid && is_in(after, nest_of(v))) insert(v, after);
}

static BNView *new_overlay; /* that came with this update */
static BOOL new_tree;       /* views came or went */

static void create(BnIn *in) {
    uint64_t id = bn_u64(in), parent = bn_u64(in), after = bn_u64(in);
    uint8_t kind = bn_u8(in);
    uint32_t layer = bn_u32(in);
    uint8_t role = bn_u8(in);
    BNView *p = parent ? bn_find(parent) : bn_stage;
    if (in->bad || !id || kind > BN_KIND_CONTROL || !p || p->depth >= MOST_DEEP || bn_find(id)) return;
    /* A field or a control is UIKit's and takes no others inside. */
    if ((p->kind != BN_KIND_VIEW && p->kind != BN_KIND_SCROLL) || !is_in(after, parent ? bn_nest(p) : bn_stage)) return;
    BNView *v = [[BNView alloc] initWithFrame:CGRectZero];
    v->nid = id;
    v->born = ++births;
    v->depth = p->depth + 1;
    v->parent_id = parent;
    if (parent) v->up = p;
    v->kind = kind;
    v->layer_no = layer;
    v->access.role = role;
    if (kind == BN_KIND_SCROLL) bn_make_scroll(v);
    views[@(id)] = v;
    insert(v, after);
    bn_view_change(v, YES);
    new_tree = YES;
    if (!parent && layer > 0) new_overlay = v;
}

static void forget(BNView *v) {
    for (BNView *c in bn_children(v)) forget(c);
    bn_forget(v);
    v->focused = NO;
    v->silent = YES;
    v->up = nil;
    bn_view_forget(v);
    [moving removeObject:v];
    [views removeObjectForKey:@(v->nid)];
}

static void remove_view(BNView *v) {
    if (!v) return;
    if (v == new_overlay) new_overlay = nil;
    new_tree = YES;
    bn_drop_focus(v);
    forget(v);
    [v removeFromSuperview];
}

static void enable_all(BNView *v, BOOL on) {
    on = on && !(v->wants & BN_DISABLED);
    if (v->inner) bn_enable_inner(v, on);
    for (BNView *c in bn_children(v)) enable_all(c, on);
}

static void set_wants(BNView *v, uint32_t wants) {
    uint32_t was = v->wants;
    v->wants = wants;
    if ((was ^ wants) & BN_DISABLED) enable_all(v, bn_enabled(v));
    if ((was ^ wants) & (BN_WANTS_TEXT | BN_WANTS_KEYS | BN_FOCUSABLE | BN_WANTS_PRESS)) bn_retype(v);
    if (wants & ~was & BN_WANTS_LOAD && v->kind == BN_KIND_IMAGE && v->content) bn_say(v, (BnEvent){.kind = BN_EV_LOADED, .a = v->image != NULL});
    bn_unwanted(v);
}

static NSString *address_of(NSData *image) {
    BnIn in = {image.bytes, (const uint8_t *)image.bytes + image.length, 0};
    return image.length ? bn_string(bn_image(&in).uri) : nil;
}

static void set_content(BNView *v, NSData *bytes) {
    NSString *was = v->kind == BN_KIND_IMAGE ? address_of(v->content) : nil;
    bn_view_set_content(v, bytes);
    if (v->wants & BN_WANTS_LOAD && v->kind == BN_KIND_IMAGE && ![address_of(bytes) isEqual:was]) bn_say(v, (BnEvent){.kind = BN_EV_LOADED, .a = v->image != NULL});
}

static void open_url(NSString *s) {
    NSURL *u = [NSURL URLWithString:s];
    if (u.scheme.length) [UIApplication.sharedApplication openURL:u options:@{} completionHandler:nil];
}

static void set_box(BNView *v, BnIn *in) {
    BnRect r;
    BnSides s;
    r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
    s.top = bn_f32(in); s.right = bn_f32(in); s.bottom = bn_f32(in); s.left = bn_f32(in);
    BnStick stick = bn_stick(in);
    if (v && !in->bad) bn_view_set_box(v, r, s, stick);
}

void bn_copy(NSString *s) { UIPasteboard.generalPasteboard.string = s; }

/* What the app has done in a field as the user would do it comes back to it as if the user had. */
static void as_user(void (^act)(void)) {
    BOOL was = bn_as_user;
    bn_as_user = YES;
    act();
    bn_as_user = was;
}

static BOOL apply(BnIn *all) {
    if (!bn_stage || bn_u32(all) != BN_WIRE_VERSION) return NO;
    BnIn part, *in = &part;
    while (!all->bad) {
        uint8_t op = bn_next_op(all, in);
        /* Commands act on the views as the changes before them left them. */
        if (op == BN_OP_END || op >= BN_OP_FOCUS) bn_view_flush();
        if (op == BN_OP_END) return !all->bad;
        /* Every operation up to the choice of a text names its node first. */
        BNView *v = op != BN_OP_CREATE && op != BN_OP_BLUR && op <= BN_OP_SELECT ? bn_find(bn_u64(in)) : nil;
        switch (op) {
        case BN_OP_CREATE: create(in); break;
        case BN_OP_REMOVE: remove_view(v); break;
        case BN_OP_MOVE: { uint64_t after = bn_u64(in); if (v && !in->bad) move_view(v, after); break; }
        case BN_OP_FRAME: set_box(v, in); break;
        case BN_OP_LOOK: { BnLook l = bn_look(in); if (v && !in->bad) bn_view_set_look(v, l); else bn_look_free(&l); break; }
        case BN_OP_CONTENT: {
            uint32_t n = bn_u32(in);
            const uint8_t *p = n ? bn_take(in, n) : NULL;
            if (v && !in->bad) set_content(v, [NSData dataWithBytes:p length:n]);
            break;
        }
        case BN_OP_WANTS: { uint32_t w = bn_u32(in); if (v && !in->bad) set_wants(v, w); break; }
        case BN_OP_ACCESS: { BnAccess a = bn_access(in); if (v && !in->bad) bn_view_set_access(v, a); break; }
        case BN_OP_EXTENT: {
            float w = bn_f32(in), h = bn_f32(in);
            if (v && v->holder && !in->bad) { v->extent_w = w; v->extent_h = h; bn_view_change(v, NO); }
            break;
        }
        case BN_OP_TOUCH: { BnTouch t = bn_touch(in); if (v && !in->bad) bn_set_touch(v, t); break; }
        case BN_OP_TYPING: if (v) bn_set_typing(v, in); break;
        case BN_OP_MENU: if (v) bn_set_menu(v, in); break;
        case BN_OP_CARRY: if (v) bn_set_carry(v, in); break;
        case BN_OP_FOCUS: bn_apply_focus(v); break;
        case BN_OP_BLUR: bn_blur(); break;
        case BN_OP_REVEAL: bn_reveal(v); break;
        case BN_OP_SCROLL_TO: { float x = bn_f32(in), y = bn_f32(in); BOOL smooth = bn_u8(in) != 0; if (!in->bad) bn_scroll_to(v, x, y, smooth); break; }
        case BN_OP_SELECT: { uint64_t a = bn_u64(in), b = bn_u64(in); if (!in->bad) bn_select(v, a, b); break; }
        case BN_OP_TITLE: { BnStr t = bn_str(in); if (!in->bad) bn_set_title(bn_string(t)); break; }
        case BN_OP_COPY: { BnStr t = bn_str(in); if (!in->bad) bn_copy(bn_string(t)); break; }
        case BN_OP_OPEN_URL: { BnStr t = bn_str(in); if (!in->bad) open_url(bn_string(t)); break; }
        /* An app fills what iOS gives it: these are for windows. */
        case BN_OP_RESIZE: bn_f32(in); bn_f32(in); break;
        case BN_OP_MINIMIZE: case BN_OP_MAXIMIZE: break;
        /* iOS shows and ends apps as the user wants, and asks nobody. */
        case BN_OP_SHOW: case BN_OP_ANSWER: break;
        case BN_OP_RESTORE: bn_set_fullscreen(NO); break;
        case BN_OP_BACK: { BOOL on = bn_u8(in) != 0; if (!in->bad) bn_want_back(on); break; }
        case BN_OP_APPEARANCE: { uint8_t look = bn_u8(in); if (!in->bad) bn_set_appearance(look); break; }
        case BN_OP_ANNOUNCE: { BOOL at_once = bn_u8(in) != 0; BnStr t = bn_str(in); if (!in->bad) bn_announce(bn_string(t), at_once); break; }
        case BN_OP_READER_FOCUS: bn_read_from(bn_find(bn_u64(in))); break;
        case BN_OP_LANGUAGE: { bn_u8(in); BnStr tag = bn_str(in); if (!in->bad) bn_set_language(bn_string(tag)); break; }
        case BN_OP_HAPTIC: { uint8_t tap = bn_u8(in); if (!in->bad) bn_haptic(tap); break; }
        case BN_OP_STATUS_BAR: { uint8_t text = bn_u8(in); BOOL hidden = bn_u8(in) != 0, animated = bn_u8(in) != 0; if (!in->bad) bn_set_status_bar(text, hidden, animated); break; }
        case BN_OP_ORIENTATIONS: { uint32_t which = bn_u32(in); if (!in->bad) bn_set_orientations(which); break; }
        case BN_OP_APP_SETTINGS: bn_open_settings(); break;
        case BN_OP_FULLSCREEN: { BOOL on = bn_u8(in) != 0; if (!in->bad) bn_set_fullscreen(on); break; }
        case BN_OP_PASTE: bn_paste_into(bn_find(bn_u64(in))); break;
        case BN_OP_FINGER: { uint32_t finger = bn_u32(in); uint64_t node = bn_u64(in); if (!in->bad) bn_finger_to(finger, node); break; }
        case BN_OP_TAKE_DROP: { BOOL yes = bn_u8(in) != 0; if (!in->bad) bn_take_drop(yes); break; }
        case BN_OP_INSERT: { BNView *to = bn_find(bn_u64(in)); BnStr t = bn_str(in); if (to && !in->bad) as_user(^{ bn_type(to, bn_string(t)); }); break; }
        case BN_OP_END_COMPOSING: { BNView *to = bn_find(bn_u64(in)); if (to) as_user(^{ bn_end_composing(to); }); break; }
        case BN_OP_EDIT: { uint8_t what = bn_u8(in); BNView *to = bn_find(bn_u64(in)); if (!in->bad) as_user(^{ bn_edit(what, to); }); break; }
        case BN_OP_TAKE_KEYS: bn_take_keys(in); break;
        /* The keys of a keyboard that is attached come one by one without a field, and no input method is at work then. */
        case BN_OP_TYPE_INTO: break;
        case BN_OP_ZOOM_TO: {
            BNView *to = bn_find(bn_u64(in));
            float zoom = bn_f32(in), x = bn_f32(in), y = bn_f32(in);
            BOOL smooth = bn_u8(in) != 0;
            if (!in->bad) bn_zoom_to(to, zoom, x, y, smooth);
            break;
        }
        case BN_OP_PASS_KEY: { BOOL on = bn_u8(in) != 0; if (!in->bad) bn_pass_key(on); break; }
        case BN_OP_TYPE_AT: {
            BNView *at = bn_find(bn_u64(in));
            float x = bn_f32(in), y = bn_f32(in), w = bn_f32(in), h = bn_f32(in);
            if (at && !in->bad) bn_type_at(at, CGRectMake(x, y, w, h));
            break;
        }
        default: break; /* from a later version of the core */
        }
        all->bad |= part.bad;
    }
    bn_view_flush();
    return NO;
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    @autoreleasepool {
        __block BnIn in = {bytes, bytes + len, 0};
        __block BOOL whole = NO;
        uint64_t since = births;
        bn_applying = YES;
        bn_quietly(^{ whole = apply(&in); });
        bn_applying = NO;
        bn_focus_changed();
        bn_read_out(since);
        if (new_tree) bn_tree_changed(new_overlay);
        new_tree = NO;
        new_overlay = nil;
        bn_hover_again();
        return whole;
    }
}
