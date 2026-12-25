// Ported in part from nsh crates/nsh-platform-linux/src/native.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What all hosts do alike for views that apps and libraries make: see bn_element.h. */
#include "bn_element.h"

struct BnElement {
    const BnElementClass *of;
    uint64_t id;
    void *view, *parent, *own;
    BnPlace at;
    int placed, ended;
};

typedef struct Known { struct Known *next; const BnElementClass *of; } Known;
typedef struct Missing { struct Missing *next; char name[]; } Missing;

static Known *known;     /* the newest first */
static Missing *missing; /* the names that it said it does not know */
static BnElementPush push_event;

void bn_add_element(const BnElementClass *c) {
    Known *k = malloc(sizeof *k);
    if (!k) return;
    k->of = c;
    k->next = known;
    known = k;
}

void bn_element_host(BnElementPush push) { push_event = push; }

void *bn_element_view(const BnElement *e) { return e ? e->view : NULL; }
void *bn_element_parent(const BnElement *e) { return e ? e->parent : NULL; }
void bn_element_keep(BnElement *e, void *own) { e->own = own; }
void *bn_element_kept(const BnElement *e) { return e->own; }

static char *copy_of(BnStr s) {
    char *out = malloc((size_t)s.len + 1);
    if (!out) return NULL;
    memcpy(out, s.p, s.len);
    out[s.len] = 0;
    return out;
}

char *bn_element_string(BnValue v) {
    BnStr none = {"", 0};
    return copy_of(v.kind == BN_VALUE_TEXT ? v.text : none);
}

static void tell(const BnElement *e, uint32_t kind, double a, double b, const char *text) {
    if (e && !e->ended && push_event) push_event(e->id, kind, a, b, text);
}

void bn_element_tell(BnElement *e, BnTell t) {
    if (!t.bad && t.len) tell(e, BN_EV_TOLD, 0, 0, t.p);
    bn_tell_free(&t);
}

void bn_element_size(BnElement *e, double w, double h) { tell(e, BN_EV_OWN_SIZE, w > 0 ? w : 0, h > 0 ? h : 0, ""); }
void bn_element_leave(BnElement *e, int back) { tell(e, BN_EV_LEAVES, back != 0, 0, ""); }

static void say_missing(BnStr name) {
    for (Missing *m = missing; m; m = m->next) {
        if (bn_is(name, m->name)) return;
    }
    Missing *m = malloc(sizeof *m + name.len + 1);
    if (!m) return;
    memcpy(m->name, name.p, name.len);
    m->name[name.len] = 0;
    m->next = missing;
    missing = m;
    fprintf(stderr, "native: nothing makes the element \"%s\" here, so its box is empty\n", m->name);
}

BnElement *bn_element_make(uint64_t id, BnStr name, void *parent) {
    const Known *k = known;
    while (k && !bn_is(name, k->of->name)) k = k->next;
    if (!k) { say_missing(name); return NULL; }
    BnElement *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->of = k->of;
    e->id = id;
    e->parent = parent;
    e->view = e->of->make(e);
    return e;
}

void bn_element_attrs(BnElement *e, BnIn *in) {
    uint16_t n = bn_u16(in);
    for (uint16_t i = 0; i < n && !in->bad; i++) {
        BnStr name = bn_str(in);
        BnValue v = bn_value(in);
        char *s = e && e->of->set && !in->bad ? copy_of(name) : NULL;
        if (s) e->of->set(e, s, v);
        free(s);
    }
}

void bn_element_command(BnElement *e, BnIn *in) {
    BnStr name = bn_str(in);
    BnValue args = bn_fields(in);
    char *s = e && e->of->command && !in->bad ? copy_of(name) : NULL;
    if (s) e->of->command(e, s, args);
    free(s);
}

int bn_element_focus(BnElement *e, int how) { return e && e->of->focus ? e->of->focus(e, how) : 0; }

void bn_element_place(BnElement *e, const BnPlace *at) {
    if (!e || (e->placed && memcmp(&e->at, at, sizeof *at) == 0)) return;
    e->placed = 1;
    e->at = *at;
    if (e->of->placed) e->of->placed(e, at);
}

void bn_element_end(BnElement *e) {
    if (!e) return;
    e->ended = 1;
    if (e->of->end) e->of->end(e);
    free(e);
}
