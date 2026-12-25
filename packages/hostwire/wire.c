/* A host that shows nothing: it says what it would have to show. */
#define BN_KNOWS_RARE
#define BN_KNOWS_MOTION
#include "../../desktop/host/bn_wire.h"
#include "../../desktop/host/element.c"
#include <stdarg.h>

typedef struct { char *p; size_t len, room; } Out;

static void put(Out *o, const char *s, size_t n) {
    if (o->len < o->room) memcpy(o->p + o->len, s, n < o->room - o->len ? n : o->room - o->len);
    o->len += n;
}

static void say(Out *o, const char *how, ...) {
    char s[512];
    va_list list;
    va_start(list, how);
    int n = vsnprintf(s, sizeof s, how, list);
    va_end(list);
    if (n > 0) put(o, s, (size_t)n < sizeof s ? (size_t)n : sizeof s - 1);
}

static void say_str(Out *o, const char *name, BnStr s) { say(o, " %s=\"%.*s\"", name, (int)s.len, s.p); }
static void say_u(Out *o, const char *name, uint32_t v) { if (v) say(o, " %s=%u", name, v); }
static void say_ink(Out *o, const char *name, uint32_t v) { if (v) say(o, " %s=#%08x", name, v); }
static void say_f(Out *o, const char *name, float v) { if (v != 0) say(o, " %s=%g", name, v); }
static void say_at(Out *o, BnOffset x) { say(o, "%g%+g%%", x.px, x.share * 100); }

/* ---- looks ---- */

static void say_stops(Out *o, const BnGradient *g) {
    say(o, "(kind=%u angle=%g x=%g y=%g%s", g->kind, g->angle, g->x, g->y, g->repeating ? " repeating" : "");
    for (int i = 0; i < g->n; i++) say(o, " #%08x@%g", g->stops[i].color, g->stops[i].at);
    say(o, ")");
}

static void say_filters(Out *o, const char *name, const BnFilter *f, int n) {
    if (!n) return;
    say(o, " %s=(", name);
    for (int i = 0; i < n; i++) {
        say(o, "%s%u:%g", i ? " " : "", f[i].kind, f[i].v[0]);
        if (f[i].kind == BN_FILTER_SHADOW) say(o, ",%g,%g,#%08x", f[i].v[1], f[i].v[2], f[i].color);
        if (f[i].kind == BN_FILTER_COLORS) say(o, "..%g", f[i].v[19]);
    }
    say(o, ")");
}

static void say_more(Out *o, const BnMore *m) {
    say_u(o, "exact-cursor", m->cursor);
    if (m->glass) say(o, " glass=(%s%s#%08x)", m->glass_clear ? "clear " : "", m->glass_interactive ? "interactive " : "", m->glass_tint);
    say_u(o, "material", m->material);
    if (m->mac) say(o, " mac=(%u behind=%u active=%u)", m->mac, m->mac_behind_window, m->mac_active);
    if (m->ripple) say(o, " ripple=(%s%s#%08x %g)", m->ripple_borderless ? "borderless " : "", m->ripple_foreground ? "foreground " : "", m->ripple_color, m->ripple_radius);
    say_f(o, "elevation", m->elevation);
    if (m->blur_behind_window) say(o, " blur-behind-window");
}

static void say_look(Out *o, BnIn *in) {
    BnLook l = bn_look(in);
    say_ink(o, "bg", l.bg);
    for (int i = 0; i < l.n_gradients; i++) { say(o, " gradient="); say_stops(o, &l.gradients[i]); }
    if (l.opacity != 1) say(o, " opacity=%g", l.opacity);
    say_f(o, "blur", l.blur);
    say_u(o, "cursor", l.cursor);
    const BnRare *r = l.rare;
    if (r) {
        say_filters(o, "filters", r->filters, r->n_filters);
        say_filters(o, "backdrop", r->backdrop, r->n_backdrop);
        say_u(o, "blend", r->blend);
        if (r->shaped && r->shape.kind == BN_SHAPE_INSET) {
            say(o, " inset=(");
            for (int i = 0; i < 4; i++) { if (i) say(o, " "); say_at(o, r->shape.inset[i]); }
            say(o, " round %g %g %g %g)", r->shape.radius[0], r->shape.radius[1], r->shape.radius[2], r->shape.radius[3]);
        } else if (r->shaped) {
            say(o, " polygon=(%u", r->shape.kind);
            for (int i = 0; i < r->shape.n; i++) { say(o, " "); say_at(o, r->shape.points[2 * i]); say(o, ","); say_at(o, r->shape.points[2 * i + 1]); }
            say(o, ")");
        }
        if (r->masked) { say(o, " mask="); say_stops(o, &r->mask); }
        if (r->n_steps) say(o, " steps=(");
        for (int i = 0; i < r->n_steps; i++) say(o, "%s%u:%g", i ? " " : "", r->steps[i].kind, r->steps[i].by);
        if (r->n_steps) say(o, ")");
        say_f(o, "perspective", r->perspective);
        if (r->animation) say(o, " keyframes=(%u %g %g %u)", r->keyframes, r->ms, r->delay, r->times);
        for (int i = 0; i < r->n_timings; i++) say(o, " timing=(%u %g %g)", r->timings[i].props, r->timings[i].ms, r->timings[i].delay);
        say_ink(o, "accent", r->accent);
        say_u(o, "presses", r->presses);
        if (r->bg_in_text) say(o, " bg-in-text");
        if (r->smooth) say(o, " smooth");
        if (r->back_hidden) say(o, " back-hidden");
        say_more(o, &r->more);
    }
    bn_look_free(&l);
}

/* ---- texts and pictures ---- */

static void say_letters(Out *o, BnLetters l) {
    if (l.line_color || l.line_form || l.line_width != 0) say(o, " line=(#%08x %u %g)", l.line_color, l.line_form, l.line_width);
    if (l.line_offset == l.line_offset && l.line_offset != 0) say(o, " line-offset=%g", l.line_offset);
    if (l.raise) say(o, " raise=(%u %g)", l.raise, l.raise_by);
    for (int i = 0; i < l.n_shadows; i++) { BnShadow s = bn_letter_shadow(&l.shadows); say(o, " shadow=(%g %g %g #%08x)", s.x, s.y, s.blur, s.color); }
    for (int i = 0; i < l.n_features; i++) { BnFeature f = bn_feature(&l.features); say(o, " feature=(%.*s %u)", (int)f.tag.len, f.tag.p, f.value); }
    for (int i = 0; i < l.n_axes; i++) { BnAxis a = bn_axis(&l.axes); say(o, " axis=(%.*s %g)", (int)a.tag.len, a.tag.p, a.value); }
    say_f(o, "indent", l.indent);
    say_ink(o, "selection", l.selection);
    say_ink(o, "caret", l.caret);
    if (l.clear) say(o, " clear");
    if (l.pretty) say(o, " pretty");
    if (l.antialiased) say(o, " antialiased");
    say_u(o, "runs", l.runs);
    if (l.lang.len) say_str(o, "lang", l.lang);
    if (l.bg_radius != 0 || l.bg_pad_x != 0 || l.bg_pad_y != 0) say(o, " box=(%g %g %g)", l.bg_radius, l.bg_pad_x, l.bg_pad_y);
    if (l.copied) say_str(o, "copies", l.copies);
}

static void say_text(Out *o, BnIn *in) {
    BnText t = bn_text(in);
    say_u(o, "align", t.align);
    say_u(o, "lines", t.lines);
    if (!t.wrap) say(o, " nowrap");
    if (t.selectable) say(o, " selectable");
    for (uint32_t i = 0; i < t.spans && !in->bad; i++) {
        BnSpan s = bn_span(in);
        say_str(o, "span", s.text);
        if (s.link.len) say_str(o, "link", s.link);
        say_ink(o, "ink", s.style.color);
        say_u(o, "decoration", s.style.decoration);
        say_ink(o, "bg", s.style.bg);
    }
    if (!bn_more(in)) return;
    BnTextMore m = bn_text_more(in);
    say_u(o, "cut", m.cut);
    say_f(o, "at", m.at);
    for (int i = 0; i < m.n && !in->bad; i++) { say(o, " letters-of-%u:", bn_u32(in)); say_letters(o, bn_letters(in)); }
}

static void say_image(Out *o, BnIn *in) {
    BnImage i = bn_image(in);
    say_str(o, "uri", i.uri);
    say_u(o, "fit", i.fit);
    say_ink(o, "tint", i.tint);
    say(o, " at="); say_at(o, i.x); say(o, ","); say_at(o, i.y);
    if (i.hard) say(o, " hard");
    say_f(o, "blur", i.blur);
}

static void say_picture(Out *o, BnPicture p) {
    if (p.pixels) say(o, " %u by %u", p.w, p.h);
    say(o, " bytes=%u:", p.len);
    for (uint32_t i = 0; i < p.len && i < 8; i++) say(o, " %d", p.bytes[i]);
}

static void say_font(Out *o, BnFont f) {
    say_str(o, "family", f.family);
    say_u(o, "weight", f.weight);
    say_u(o, "slant", f.slant);
    if (f.bytes) say(o, " bytes=%u", f.len); else say_str(o, "path", f.path);
}

static void say_access(Out *o, BnAccess a) {
    say_u(o, "role", a.role);
    if (a.label.len) say_str(o, "label", a.label);
    if (a.description.len) say_str(o, "description", a.description);
    for (int i = 0; i < a.n_actions; i++) say_str(o, "can", bn_action(&a.actions).label);
    if (a.test_id.len) say_str(o, "test", a.test_id);
    if (a.has_text) say_str(o, "text", a.text);
    for (uint32_t i = 0; i < a.n_lines; i++) { BnLine l = bn_line(&a.lines); say(o, " %d..%d", (int)l.from, (int)l.to); }
    if (a.href.len) say_str(o, "href", a.href);
    if (a.html.len) say_str(o, "html", a.html);
}

/* ---- elements ---- */

static void say_value(Out *o, BnValue v) {
    switch (v.kind) {
    case BN_VALUE_FLAG: say(o, v.flag ? "yes" : "no"); break;
    case BN_VALUE_NUMBER: say(o, "%g", v.number); break;
    case BN_VALUE_TEXT: say(o, "\"%.*s\"", (int)v.text.len, v.text.p); break;
    case BN_VALUE_COLOR: say(o, "#%08x", v.color); break;
    case BN_VALUE_BYTES: say(o, "%u bytes", v.text.len); break;
    case BN_VALUE_LIST: case BN_VALUE_FIELDS:
        say(o, v.kind == BN_VALUE_LIST ? "[" : "{");
        for (uint32_t i = 0; i < v.n; i++) {
            if (i) say(o, " ");
            if (v.kind == BN_VALUE_FIELDS) { BnStr k = bn_str(&v.in); say(o, "%.*s:", (int)k.len, k.p); }
            say_value(o, bn_value(&v.in));
        }
        say(o, v.kind == BN_VALUE_LIST ? "]" : "}");
        break;
    default: say(o, "nothing");
    }
}

/* ---- what moves ---- */

static void say_moves(Out *o, const char *name, const BnMoveStop *s, int n, int colored) {
    say(o, " %s=(", name);
    for (int i = 0; i < n; i++) {
        say(o, "%s%g:", i ? " " : "", s[i].at);
        if (colored) say(o, "#%08x", s[i].color); else say(o, "%g", s[i].value);
    }
    say(o, ")");
}
static void say_track(Out *o, const BnTrack *t) {
    say(o, " slot=%u prop=%u", t->slot, t->prop);
    if (t->name && *t->name) say(o, " name=\"%s\"", t->name);
    say_f(o, "fps", t->fps);
    if (t->repeats) say(o, " again=%g", t->again);
    if (t->follows) say(o, " %s", t->what == BN_SCROLLED_X ? "across" : t->what == BN_SCROLLED_Y ? "down" : t->what == BN_PULLED_X ? "pulled-across" : "pulled-down");
    if (t->within) say(o, " within=(%g %g now %g)", t->lo, t->hi, t->held);
    if (t->n) say_moves(o, "stops", t->stops, t->n, t->colored && !t->follows);
    say_f(o, "before", t->before);
    say_f(o, "behind", t->behind);
    if (t->n_colors) say_moves(o, "colors", t->colors, t->n_colors, 1);
}

/* The kinds of the nodes of one buffer, as only they say what a content is. */
enum { MOST = 256 };
typedef struct { uint64_t id; uint8_t kind; BnElement *element; BnPlace at; } Seen;

static Seen *find(Seen *all, int n, uint64_t id) {
    for (int i = n - 1; i >= 0; i--) if (all[i].id == id) return &all[i];
    return NULL;
}

size_t bn_say_changes(const uint8_t *bytes, size_t len, uint8_t *out, size_t cap) {
    Out o = {(char *)out, 0, cap};
    BnIn in = {bytes, bytes + len, 0}, op;
    static Seen nodes[MOST];
    int n = 0;
    if (bn_u32(&in) != BN_WIRE_VERSION) in.bad = 1;
    for (uint8_t code; (code = bn_next_op(&in, &op)) != BN_OP_END;) {
        /* These are about no node. */
        if (code == BN_OP_KEEP_PICTURE || code == BN_OP_DROP_PICTURE || code == BN_OP_KEEP_FONT) {
            say(&o, code == BN_OP_KEEP_PICTURE ? "keep" : code == BN_OP_DROP_PICTURE ? "drop" : "font");
            if (code == BN_OP_KEEP_FONT) say_font(&o, bn_kept_font(&op)); else say_str(&o, "name", bn_str(&op));
            if (code == BN_OP_KEEP_PICTURE) say_picture(&o, bn_picture(&op));
            say(&o, op.bad ? " BAD\n" : bn_more(&op) ? " MORE\n" : "\n");
            continue;
        }
        /* Its first number is the node's, for all that is said here. */
        uint64_t id = bn_u64(&op);
        Seen *of = find(nodes, n, id);
        if (code == BN_OP_CREATE) {
            bn_u64(&op); bn_u64(&op);
            if (n < MOST) nodes[n++] = (Seen){.id = id, .kind = bn_u8(&op)};
            continue;
        }
        if (code == BN_OP_CONTENT) bn_u32(&op); /* how many bytes follow */
        if (code == BN_OP_LOOK) { say(&o, "look"); say_look(&o, &op); }
        else if (code == BN_OP_CONTENT && of && of->kind == BN_KIND_TEXT) { say(&o, "text"); say_text(&o, &op); }
        else if (code == BN_OP_CONTENT && of && of->kind == BN_KIND_IMAGE) { say(&o, "image"); say_image(&o, &op); }
        else if (code == BN_OP_CONTENT && of && of->kind == BN_KIND_NATIVE) { say(&o, "element"); say_str(&o, "name", bn_str(&op)); }
        else if (code == BN_OP_ACCESS) { say(&o, "access"); say_access(&o, bn_access(&op)); }
        else if (code == BN_OP_ATTRS) {
            say(&o, "attrs");
            for (int i = bn_u16(&op); i > 0 && !op.bad; i--) { BnStr k = bn_str(&op); say(&o, " %.*s=", (int)k.len, k.p); say_value(&o, bn_value(&op)); }
        }
        else if (code == BN_OP_ANIMATE || code == BN_OP_DRIVE) {
            BnTrack t = bn_track(&op, code);
            say(&o, code == BN_OP_ANIMATE ? "animate" : "drive");
            say_track(&o, &t);
            bn_track_free(&t);
        }
        else if (code == BN_OP_TELL) { BnStr k = bn_str(&op); say(&o, "tell %.*s ", (int)k.len, k.p); say_value(&o, bn_fields(&op)); }
        else if (code == BN_OP_SNAPSHOT) say(&o, "snapshot of=%s scale=%g", of ? "a node" : "nothing", bn_f32(&op));
        else if (code == BN_OP_FOCUS_INTO) say(&o, "focus-into%s", bn_u8(&op) ? " back" : "");
        else continue;
        say(&o, op.bad ? " BAD\n" : bn_more(&op) ? " MORE\n" : "\n");
    }
    if (in.bad) say(&o, "BAD\n");
    return o.len;
}

/* ---- a host with elements ---- */

static Out *played;
static char last_told[1024];
static size_t last_len;

static void push(uint64_t id, uint32_t kind, double a, double b, const char *text) {
    /* As a host hands an event on: see read_signal in native/signal.blood. */
    char *p = last_told;
    double numbers[5] = {0, a, b, 0, 0}; /* the time first */
    uint32_t rest[3] = {0, 0, (uint32_t)strlen(text)};
    if (BN_EVENT_HEAD + (size_t)rest[2] > sizeof last_told) return;
    *p++ = (char)kind;
    memcpy(p, &id, 8); p += 8;
    memcpy(p, numbers, sizeof numbers); p += sizeof numbers;
    memcpy(p, rest, sizeof rest); p += sizeof rest;
    memcpy(p, text, rest[2]);
    last_len = BN_EVENT_HEAD + rest[2];
}

size_t bn_last_told(uint8_t *out, size_t cap) {
    size_t n = last_len < cap ? last_len : cap;
    memcpy(out, last_told, n);
    last_len = 0;
    return n;
}

static void *badge_make(BnElement *e) { say(played, "made\n"); bn_element_keep(e, played); return played; }
static void badge_set(BnElement *e, const char *name, BnValue v) {
    say(played, "%s=", name);
    say_value(played, v);
    say(played, "\n");
    if (strcmp(name, "text") != 0) return;
    char *s = bn_element_string(v);
    bn_element_size(e, (double)(8 * strlen(s)), 20);
    free(s);
}
static void badge_command(BnElement *e, const char *name, BnValue args) {
    say(played, "%s level=%g\n", name, bn_named(args, "level").number);
    if (strcmp(name, "leave") == 0) bn_element_leave(e, 1);
    if (strcmp(name, "tap") != 0) return;
    BnTell t = bn_tell("tapped");
    bn_tell_number(&t, "x", -1.5e-7);
    bn_tell_flag(&t, "twice", 1);
    bn_tell_string(&t, "note", "caf\xc3\xa9\x1fno");
    bn_tell_color(&t, "ink", 0xff0000ffu);
    bn_tell_open(&t, "marks", '[');
    bn_tell_open(&t, "", '{');
    bn_tell_number(&t, "at", 3);
    bn_tell_shut(&t, '}');
    bn_tell_none(&t, "");
    bn_tell_shut(&t, ']');
    bn_tell_flag(&t, "end", 0);
    bn_element_tell(e, t);
}
static void badge_placed(BnElement *e, const BnPlace *at) { (void)e; say(played, "placed %g %g, sees %g %g\n", at->w, at->h, at->seen_w, at->seen_h); }
static int badge_focus(BnElement *e, int how) { (void)e; say(played, "focus %d\n", how); return 1; }
static void badge_end(BnElement *e) { say(played, "ended%s\n", bn_element_kept(e) && bn_element_view(e) ? "" : " without its view"); }

size_t bn_play_elements(const uint8_t *bytes, size_t len, uint8_t *out, size_t cap) {
    static const BnElementClass badge = {
        .name = "acme/badge", .make = badge_make, .set = badge_set, .command = badge_command, .placed = badge_placed, .focus = badge_focus, .end = badge_end,
    };
    static Seen nodes[MOST];
    static int n;
    Out o = {(char *)out, 0, cap};
    BnIn in = {bytes, bytes + len, 0}, op;
    if (!push_event) { bn_element_host(push); bn_add_element(&badge); }
    played = &o;
    if (bn_u32(&in) != BN_WIRE_VERSION) in.bad = 1;
    for (uint8_t code; (code = bn_next_op(&in, &op)) != BN_OP_END;) {
        uint64_t id = bn_u64(&op);
        Seen *of = find(nodes, n, id);
        if (code == BN_OP_CREATE) {
            bn_u64(&op); bn_u64(&op);
            if (n < MOST) nodes[n++] = (Seen){.id = id, .kind = bn_u8(&op)};
            continue;
        }
        if (!of || of->kind != BN_KIND_NATIVE) continue;
        if (code == BN_OP_REMOVE) { bn_element_end(of->element); *of = (Seen){0}; }
        if (code == BN_OP_CONTENT) { bn_u32(&op); of->element = bn_element_make(id, bn_str(&op), NULL); }
        if (code == BN_OP_ATTRS) bn_element_attrs(of->element, &op);
        if (code == BN_OP_TELL) bn_element_command(of->element, &op);
        if (code == BN_OP_FOCUS_INTO) bn_element_focus(of->element, bn_u8(&op) ? BN_FOCUS_BACK : BN_FOCUS_FORWARD);
        if (code == BN_OP_FRAME) {
            BnPlace *at = &of->at;
            at->scale = 1;
            at->x = bn_f32(&op); at->y = bn_f32(&op); at->w = at->seen_w = bn_f32(&op); at->h = at->seen_h = bn_f32(&op);
        }
        /* Its box comes before what is in it. Being told twice does nothing. */
        bn_element_place(of->element, &of->at);
        bn_element_place(of->element, &of->at);
    }
    played = NULL;
    return o.len;
}

/* A host that keeps the tracks of its nodes from one buffer to the next. */
static struct { uint64_t id; BnTracks tracks; } movers[MOST];
static int n_movers;
static double scrolled;

static double scrolled_by(void *data, uint64_t of, uint8_t what) {
    (void)data; (void)of;
    return what == BN_SCROLLED_Y ? scrolled : what == BN_PULLED_Y && scrolled < 0 ? -scrolled : 0;
}

/* Takes in the tracks of a buffer, or forgets all if it is empty. */
void bn_keep_tracks(const uint8_t *bytes, size_t len) {
    BnIn in = {bytes, bytes + len, 0}, op;
    if (!len) { while (n_movers) bn_tracks_clear(&movers[--n_movers].tracks); return; }
    bn_u32(&in);
    for (uint8_t code; (code = bn_next_op(&in, &op)) != BN_OP_END;) {
        if (code != BN_OP_ANIMATE && code != BN_OP_DRIVE && code != BN_OP_REMOVE) continue;
        uint64_t id = bn_u64(&op);
        int i = 0;
        while (i < n_movers && movers[i].id != id) i++;
        if (code == BN_OP_REMOVE) {
            if (i == n_movers) continue;
            bn_tracks_clear(&movers[i].tracks);
            movers[i] = movers[--n_movers];
            continue;
        }
        if (i == MOST) continue;
        if (i == n_movers) { n_movers++; movers[i].id = id; memset(&movers[i].tracks, 0, sizeof movers[i].tracks); }
        BnTrack t = bn_track(&op, code);
        if (!op.bad) bn_tracks_put(&movers[i].tracks, t);
    }
}

/* What they say at the time `now` with everything scrolled down to `y`: a line for each node. */
size_t bn_say_moved(double now, double y, uint8_t *out, size_t cap) {
    Out o = {(char *)out, 0, cap};
    scrolled = y;
    for (int i = 0; i < n_movers; i++) {
        BnMoved m;
        int moving = bn_tracks_at(&movers[i].tracks, now, scrolled_by, NULL, &m);
        say(&o, "%s", moving ? "moves" : "rests");
        if (m.fps > 0) say(&o, " fps=%g", m.fps);
        const char *names[] = {"opacity", "x", "y", "rotate", "rotate-x", "rotate-y"};
        const float values[] = {m.opacity, m.x, m.y, m.rotate, m.rotate_x, m.rotate_y};
        for (int k = 0; k < 6; k++) if (m.has >> k & 1) say(&o, " %s=%.3f", names[k], values[k]);
        if (m.has & (1 << BN_PROP_SCALE | 1 << BN_PROP_SCALE_X | 1 << BN_PROP_SCALE_Y)) say(&o, " scale=%.3f,%.3f", m.scale_x, m.scale_y);
        if (m.has >> BN_PROP_BACKGROUND & 1) say(&o, " bg=#%08x", m.background);
        if (m.has >> BN_PROP_BORDER_COLOR & 1) say(&o, " border=#%08x", m.border);
        if (m.has >> BN_PROP_COLOR & 1) say(&o, " color=#%08x", m.color);
        if (m.has >> BN_PROP_RADIUS_TL & 15) say(&o, " radius=%.3f,%.3f,%.3f,%.3f", m.radius[0], m.radius[1], m.radius[2], m.radius[3]);
        if (m.has >> BN_PROP_LEFT & 15) say(&o, " box=%.3f,%.3f,%.3f,%.3f", m.left, m.top, m.width, m.height);
        if (m.has >> BN_PROP_STICKY_TOP & 3) say(&o, " sticky=%.3f,%.3f", m.sticky_top, m.sticky_left);
        for (int k = 0; k < movers[i].tracks.n; k++) {
            BnTrack *t = &movers[i].tracks.all[k];
            uint32_t c = 0;
            int goes = 0;
            if (t->prop != BN_PROP_ATTR) continue;
            double v = bn_track_at(t, now, scrolled_by, NULL, &c, &goes);
            if (t->colored) say(&o, " %s=#%08x", t->name, c); else say(&o, " %s=%.3f", t->name, v);
        }
        say(&o, "\n");
    }
    return o.len;
}
