/* Drives the library of ios/example through its C functions, as a host does, and looks at what the
 * library asks a host to show. The host here keeps the tree of nodes and draws nothing. run.sh
 * builds and runs it. */
#include "../../desktop/host/bn_wire.h"
#include "../host/mobile_host.h"
#include "../../desktop/host/native_host.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(what) (checks++, (what) ? (void)0 : (void)(failures++, printf("steps.c:%d: %s\n", __LINE__, #what)))

/* ---- the host ---- */

enum { MOST = 512, LETTERS = 256 };
typedef struct {
    uint64_t id, parent;
    uint32_t kind, layer, wants;
    uint8_t role, control;
    double value;
    BnRect box;
    char text[LETTERS]; /* of a text, a field or a button */
} Node;
static Node nodes[MOST];
static int n_nodes, updates, creates, unread, frames_wanted, quits;
static atomic_int woken;
static char kept[1024];
static size_t kept_len;
static uint64_t focused;
static int goes_back = -1, backs_said; /* what the last BN_OP_BACK said, and how many there were */

static Node *find(uint64_t id) {
    for (int i = 0; i < n_nodes; i++) if (nodes[i].id == id) return &nodes[i];
    return NULL;
}

static void drop(uint64_t id) {
    for (int i = 0; i < n_nodes; i++) if (nodes[i].parent == id) { drop(nodes[i].id); i = -1; }
    Node *n = find(id);
    if (n) *n = nodes[--n_nodes];
}

static void copy_text(Node *n, BnStr s) {
    size_t have = strlen(n->text), len = s.len < LETTERS - 1 - have ? s.len : LETTERS - 1 - have;
    memcpy(n->text + have, s.p, len);
    n->text[have + len] = 0;
}

static void content(Node *n, BnIn in) {
    n->text[0] = 0;
    if (n->kind == BN_KIND_TEXT) {
        BnText t = bn_text(&in);
        for (uint32_t i = 0; i < t.spans && !in.bad; i++) copy_text(n, bn_span(&in).text);
    } else if (n->kind == BN_KIND_INPUT) {
        copy_text(n, bn_field(&in).text);
    } else if (n->kind == BN_KIND_CONTROL) {
        BnControl c = bn_control(&in);
        n->control = c.kind;
        n->value = c.value;
        copy_text(n, c.label);
    }
    if (in.bad) unread++;
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    BnIn in = {bytes, bytes + len, 0};
    updates++;
    if (bn_u32(&in) != BN_WIRE_VERSION) { unread++; return 0; }
    for (;;) {
        BnIn part;
        uint8_t op = bn_next_op(&in, &part);
        if (op == BN_OP_END || in.bad) break;
        Node *n = op != BN_OP_CREATE && op != BN_OP_BLUR && op <= BN_OP_SELECT ? find(bn_u64(&part)) : NULL;
        switch (op) {
        case BN_OP_CREATE: {
            Node new = {.id = bn_u64(&part), .parent = bn_u64(&part)};
            bn_u64(&part);
            new.kind = bn_u8(&part); new.layer = bn_u32(&part); new.role = bn_u8(&part);
            if (n_nodes == MOST || find(new.id) || (new.parent && !find(new.parent))) { unread++; break; }
            nodes[n_nodes++] = new;
            creates++;
            break;
        }
        case BN_OP_REMOVE: if (n) drop(n->id); break;
        case BN_OP_MOVE: bn_u64(&part); break;
        case BN_OP_FRAME: {
            BnRect r = {bn_f32(&part), bn_f32(&part), bn_f32(&part), bn_f32(&part)};
            for (int i = 0; i < 4; i++) bn_f32(&part);
            if (n) n->box = r;
            break;
        }
        case BN_OP_LOOK: { BnLook l = bn_look(&part); bn_look_free(&l); break; }
        case BN_OP_CONTENT: {
            uint32_t size = bn_u32(&part);
            const uint8_t *p = size ? bn_take(&part, size) : NULL;
            if (n && p) content(n, (BnIn){p, p + size, 0});
            break;
        }
        case BN_OP_WANTS: { uint32_t w = bn_u32(&part); if (n) n->wants = w; break; }
        case BN_OP_ACCESS: { BnAccess a = bn_access(&part); if (n) n->role = a.role; break; }
        case BN_OP_EXTENT: bn_f32(&part); bn_f32(&part); break;
        case BN_OP_FOCUS: focused = n ? n->id : 0; break;
        case BN_OP_BLUR: focused = 0; break;
        case BN_OP_REVEAL: break;
        case BN_OP_SCROLL_TO: bn_f32(&part); bn_f32(&part); bn_u8(&part); break;
        case BN_OP_SELECT: bn_u64(&part); bn_u64(&part); break;
        case BN_OP_TOUCH: case BN_OP_TYPING: case BN_OP_MENU: part.p = part.end; break;
        case BN_OP_BACK: goes_back = bn_u8(&part); backs_said++; break;
        default: printf("steps.c: unexpected operation %d\n", op); unread++; return 0;
        }
        if (part.bad || part.p != part.end) { printf("steps.c: operation %d was not read to its end\n", op); unread++; }
    }
    if (in.bad || in.p != in.end) unread++;
    return !in.bad;
}

/* Every letter is as wide as half of its height. */
void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    static Node n;
    double mw = 0, mh = 0;
    (void)room_w;
    if (cap < 3) return;
    memset(&n, 0, sizeof n);
    n.kind = kind;
    content(&n, (BnIn){bytes, bytes + len, 0});
    if (kind == BN_KIND_TEXT) { mw = 10.0 * (double)strlen(n.text); mh = 20; }
    if (kind == BN_KIND_INPUT) { mw = 160; mh = 20; }
    if (kind == BN_KIND_CONTROL) { mw = 20 + 10.0 * (double)strlen(n.text); mh = 30; }
    out[0] = w >= 0 ? w : mw;
    out[1] = h >= 0 ? h : mh;
    out[2] = mh;
}

void bn_want_frame(void) { frames_wanted++; }
void bn_quit(void) { quits++; }
void bn_wake(void) { woken++; }
void bn_keep(const uint8_t *state, size_t len) {
    kept_len = len < sizeof kept ? len : sizeof kept;
    memcpy(kept, state, kept_len);
}

/* ---- the user ---- */

static double now;

typedef struct { uint8_t kind; uint64_t id; double a, b, c, d; uint32_t mods, code; const char *text; } Event;

static double tell(uint64_t app, Event e) {
    /* What the user changed shows already, and the app does not say it again. */
    Node *on = find(e.id);
    if (on && e.kind == BN_EV_TEXT) { on->text[0] = 0; copy_text(on, (BnStr){e.text, (uint32_t)strlen(e.text)}); }
    if (on && e.kind == BN_EV_TOGGLE) on->value = e.a;
    uint8_t out[512], *p = out;
    uint32_t len = e.text ? (uint32_t)strlen(e.text) : 0;
    const struct { const void *p; size_t n; } parts[] = {{&e.kind, 1}, {&e.id, 8}, {&now, 8}, {&e.a, 8}, {&e.b, 8}, {&e.c, 8}, {&e.d, 8}, {&e.mods, 4}, {&e.code, 4}, {&len, 4}, {e.text, len}};
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) if (parts[i].n) { memcpy(p, parts[i].p, parts[i].n); p += parts[i].n; }
    now += 16;
    double wait = bn_app_step(app, out, (size_t)(p - out), now);
    int32_t code = blood_last_trap_code();
    if (code) { printf("steps.c: the app failed: %s\n", blood_last_trap_msg()); exit(1); }
    return wait;
}

static double show(uint64_t app, uint64_t node, double w, double h, const char *edges) {
    return tell(app, (Event){.kind = BN_EV_ENV, .id = node, .a = w, .b = h, .c = 3, .d = 1, .mods = BN_ENV_APPLE | BN_ENV_TOUCH | BN_ENV_ACTIVE | BN_ENV_CORE_KEYS, .code = BN_OS_IOS, .text = edges});
}

static Node *with_text(uint32_t kind, const char *text) {
    for (int i = 0; i < n_nodes; i++) if (nodes[i].kind == kind && !strcmp(nodes[i].text, text)) return &nodes[i];
    return NULL;
}
static Node *of_kind(uint32_t kind) {
    for (int i = 0; i < n_nodes; i++) if (nodes[i].kind == kind) return &nodes[i];
    return NULL;
}
static Node *control(uint8_t kind) {
    for (int i = 0; i < n_nodes; i++) if (nodes[i].kind == BN_KIND_CONTROL && nodes[i].control == kind) return &nodes[i];
    return NULL;
}
static Node *overlay(void) {
    for (int i = 0; i < n_nodes; i++) if (!nodes[i].parent && nodes[i].layer > 0) return &nodes[i];
    return NULL;
}
static uint64_t id_of(Node *n) { return n ? n->id : 0; }

/* The lower edge of a node on the screen. */
static double lower_edge(Node *n) {
    double y = n ? n->box.y + n->box.h : NAN;
    for (n = n ? find(n->parent) : NULL; n; n = find(n->parent)) y += n->box.y;
    return y;
}
static double upper_edge(Node *n) { return n ? lower_edge(n) - n->box.h : NAN; }

static void press(uint64_t app, Node *n) { CHECK(n != NULL); if (n) tell(app, (Event){.kind = BN_EV_PRESS, .id = n->id, .a = 1}); }

static void buy(uint64_t app, const char *what) {
    uint64_t field = id_of(of_kind(BN_KIND_INPUT));
    CHECK(field != 0);
    tell(app, (Event){.kind = BN_EV_TEXT, .id = field, .text = what});
    CHECK(with_text(BN_KIND_INPUT, what) != NULL);
    tell(app, (Event){.kind = BN_EV_SUBMIT, .id = field});
}

static void *post_all(void *of) {
    for (int i = 0; i < 1000; i++) bn_post((const uint8_t *)of, strlen(of), (const uint8_t *)&i, sizeof i);
    return NULL;
}

/* ---- what it does ---- */

#define NOTCH "59\x1f" "0\x1f" "34\x1f" "0\x1f" "0"

int main(void) {
    uint64_t app = bn_app_start((const uint8_t *)"", 0);
    CHECK(app != 0);

    /* Nothing is shown before the size is known, and nothing asks for more time. */
    CHECK(tell(app, (Event){.kind = BN_EV_LOCALE, .id = BN_NEW_VIEWS, .text = "de-AT"}) < 0);
    CHECK(creates == 0);
    CHECK(show(app, BN_NEW_VIEWS, 390, 844, NOTCH) < 0);
    CHECK(with_text(BN_KIND_TEXT, "0 things to get") != NULL);
    CHECK(id_of(of_kind(BN_KIND_INPUT)) != BN_NEW_VIEWS);

    /* The page fills the screen, and what is in it keeps clear of the notch and the home indicator. */
    Node *title = with_text(BN_KIND_TEXT, "0 things to get"), *list = of_kind(BN_KIND_SCROLL);
    Node *page = title ? find(title->parent) : NULL;
    CHECK(page && page->box.w == 390 && page->box.h == 844);
    CHECK(upper_edge(title) == 59 + 16);
    CHECK(lower_edge(list) == 844 - 34 - 16);

    /* Typing, and the key that ends it. */
    buy(app, "bread");
    CHECK(with_text(BN_KIND_TEXT, "bread") != NULL);
    CHECK(with_text(BN_KIND_TEXT, "1 thing to get") != NULL);
    CHECK(with_text(BN_KIND_INPUT, "") != NULL);
    CHECK(focused != 0 && focused == id_of(of_kind(BN_KIND_INPUT)));
    buy(app, "salt \xc3\xbc");
    CHECK(with_text(BN_KIND_TEXT, "salt \xc3\xbc") != NULL);

    /* Tab moves on, over the button that is not in use now, to the first item. */
    uint64_t field = id_of(of_kind(BN_KIND_INPUT));
    tell(app, (Event){.kind = BN_EV_FOCUS, .id = field, .a = 1, .b = 1});
    tell(app, (Event){.kind = BN_EV_KEY, .id = field, .a = 1, .text = "Tab\x1f" "\x1f" "Tab\x1f"});
    CHECK(control(BN_SWITCH) && focused == id_of(control(BN_SWITCH)));

    /* Escape on a keyboard that is attached ends the editing. */
    focused = field;
    tell(app, (Event){.kind = BN_EV_FOCUS, .id = id_of(control(BN_SWITCH)), .a = 0});
    tell(app, (Event){.kind = BN_EV_FOCUS, .id = field, .a = 1, .b = 1});
    tell(app, (Event){.kind = BN_EV_KEY, .id = field, .a = 1, .text = "Escape\x1f" "\x1f" "Escape\x1f"});
    CHECK(focused == 0);

    /* The keyboard comes up: the list ends above it. Then it goes, and the phone is turned. */
    show(app, 0, 390, 844, "59\x1f" "0\x1f" "34\x1f" "0\x1f" "336");
    CHECK(lower_edge(of_kind(BN_KIND_SCROLL)) == 844 - 336 - 16);
    show(app, 0, 844, 390, "0\x1f" "59\x1f" "21\x1f" "59\x1f" "0");
    list = of_kind(BN_KIND_SCROLL);
    CHECK(lower_edge(list) == 390 - 21 - 16);
    CHECK(list && list->box.x == 59 + 16 && list->box.w == 844 - 2 * (59 + 16));
    show(app, 0, 390, 844, NOTCH);

    /* A switch, and one that the user moved while the app was busy. */
    Node *got = control(BN_SWITCH);
    CHECK(got && got->value == 0);
    tell(app, (Event){.kind = BN_EV_TOGGLE, .id = id_of(got), .a = 1});
    CHECK(control(BN_SWITCH)->value == 1);
    CHECK(with_text(BN_KIND_TEXT, "1 thing to get") != NULL);

    /* A long press asks before an item goes. */
    Node *item = find(got ? got->parent : 0);
    CHECK(item && item->wants & BN_WANTS_CONTEXT);
    CHECK(overlay() == NULL);
    tell(app, (Event){.kind = BN_EV_CONTEXT, .id = id_of(item), .a = 10, .b = 10});
    CHECK(overlay() != NULL);
    CHECK(with_text(BN_KIND_TEXT, "Take \xe2\x80\x9c" "bread\xe2\x80\x9d off the list?") != NULL);
    tell(app, (Event){.kind = BN_EV_DISMISS, .id = id_of(overlay()), .a = 1});
    CHECK(overlay() == NULL && with_text(BN_KIND_TEXT, "bread") != NULL);
    tell(app, (Event){.kind = BN_EV_CONTEXT, .id = id_of(item), .a = 10, .b = 10});
    press(app, with_text(BN_KIND_CONTROL, "Take off"));
    CHECK(overlay() == NULL && with_text(BN_KIND_TEXT, "bread") == NULL);

    /* A host that has a gesture to go back hears when it is wanted, and it closes what is open. */
    tell(app, (Event){.kind = BN_EV_FACTS, .text = "device\x1fphone\x1f" "can\x1f" "back haptics"});
    CHECK(goes_back == -1);
    Node *other = with_text(BN_KIND_TEXT, "salt \xc3\xbc");
    tell(app, (Event){.kind = BN_EV_CONTEXT, .id = other ? other->parent : 0});
    CHECK(overlay() != NULL && goes_back == 1);
    tell(app, (Event){.kind = BN_EV_BACK, .a = 1, .b = 1, .code = BN_BACK_COMMIT});
    CHECK(overlay() == NULL && goes_back == 0);

    /* The user wants larger letters. */
    tell(app, (Event){.kind = BN_EV_FACTS, .text = "text_scale\x1f" "1.5"});
    CHECK(updates > 0 && with_text(BN_KIND_TEXT, "salt \xc3\xbc") != NULL);
    tell(app, (Event){.kind = BN_EV_FACTS, .text = "text_scale\x1f" "1"});

    /* What the system may end and bring back. */
    tell(app, (Event){.kind = BN_EV_TEXT, .id = id_of(of_kind(BN_KIND_INPUT)), .text = "egg"});
    bn_app_save(app);
    CHECK(blood_last_trap_code() == 0);
    CHECK(kept_len == strlen("egg\n-salt \xc3\xbc") && !memcmp(kept, "egg\n-salt \xc3\xbc", kept_len));

    /* The app goes on in an empty view. */
    n_nodes = 0;
    creates = 0;
    tell(app, (Event){.kind = BN_EV_LOCALE, .id = BN_NEW_VIEWS, .text = "de-AT"});
    show(app, BN_NEW_VIEWS, 390, 844, NOTCH);
    CHECK(creates > 5 && with_text(BN_KIND_TEXT, "salt \xc3\xbc") && with_text(BN_KIND_INPUT, "egg"));

    /* An event about a node that is not there does nothing. */
    int before = updates;
    tell(app, (Event){.kind = BN_EV_PRESS, .id = 12345678, .a = 1});
    CHECK(updates == before);

    /* What other threads leave for the app wakes the host, and none of it stays. This app does not
     * listen to them. */
    pthread_t threads[2];
    for (int i = 0; i < 2; i++) CHECK(!pthread_create(&threads[i], NULL, post_all, i ? "radio" : "clock"));
    for (int i = 0; i < 2; i++) pthread_join(threads[i], NULL);
    CHECK(woken > 0);
    int rounds = 0;
    while (bn_app_step(app, (const uint8_t *)"", 0, now) == 0 && rounds < 1000) rounds++;
    CHECK(blood_last_trap_code() == 0);
    CHECK(rounds > 0 && rounds < 1000 && bn_posted() == 0);
    CHECK(updates == before);

    /* A second life with the state of the first, beside it. */
    n_nodes = 0;
    uint64_t again = bn_app_start((const uint8_t *)kept, kept_len);
    CHECK(again != 0 && again != app);
    show(again, BN_NEW_VIEWS, 390, 844, NOTCH);
    CHECK(with_text(BN_KIND_TEXT, "1 thing to get") && with_text(BN_KIND_TEXT, "salt \xc3\xbc") && with_text(BN_KIND_INPUT, "egg"));
    bn_app_stop(again);
    CHECK(blood_last_trap_code() == 0);

    /* The first is not touched by the end of the second. */
    n_nodes = 0;
    show(app, BN_NEW_VIEWS, 390, 844, NOTCH);
    CHECK(with_text(BN_KIND_TEXT, "salt \xc3\xbc") != NULL);
    bn_app_stop(app);

    /* An app that failed at an event is there again as it was before that one, in an empty view. */
    app = bn_app_start((const uint8_t *)kept, kept_len);
    n_nodes = 0;
    show(app, BN_NEW_VIEWS, 390, 844, NOTCH);
    buy(app, "milk");
    buy(app, "tea");
    n_nodes = 0;
    CHECK(tell(app, (Event){.kind = BN_EV_FAILED, .text = "index out of range"}) != BN_OVER);
    CHECK(with_text(BN_KIND_TEXT, "milk") && !with_text(BN_KIND_TEXT, "tea") && with_text(BN_KIND_INPUT, "tea"));
    buy(app, "tea");
    CHECK(with_text(BN_KIND_TEXT, "tea") != NULL);

    /* What the host was told before the failure still holds, and is not taken back even for a moment. */
    tell(app, (Event){.kind = BN_EV_FACTS, .text = "can\x1f" "back"});
    tell(app, (Event){.kind = BN_EV_CONTEXT, .id = with_text(BN_KIND_TEXT, "tea") ? with_text(BN_KIND_TEXT, "tea")->parent : 0});
    CHECK(overlay() != NULL && goes_back == 1);
    backs_said = n_nodes = 0;
    tell(app, (Event){.kind = BN_EV_KEY, .id = 1, .a = 1, .text = "x\x1fx"});
    CHECK(tell(app, (Event){.kind = BN_EV_FAILED, .text = "index out of range"}) != BN_OVER);
    CHECK(overlay() != NULL && backs_said == 0);
    bn_app_stop(app);
    bn_app_stop(app);
    CHECK(blood_last_trap_code() == 0);

    /* A call that fails says so instead of ending the process. */
    CHECK(bn_app_step(app, (const uint8_t *)"", 0, now) == 0);
    CHECK(blood_last_trap_code() != 0);
    CHECK(blood_last_trap_msg() != NULL && strlen(blood_last_trap_msg()) > 0);

    CHECK(unread == 0);
    CHECK(quits == 0);
    printf("%d checks, %d failed; %d updates\n", checks, failures, updates);
    return failures != 0;
}
