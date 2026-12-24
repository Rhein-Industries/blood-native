/* Ported from nsh crates/nsh-platform-windows/src/access.rs, access/uia.rs and access/table.rs
 * (Apache-2.0, Copyright 2026 Longbridge), changed.
 *
 * Tells screen readers and other programs what is in the window, through UI Automation. Each view
 * that means something is an element: it has a role, a name, states and actions. Plain containers
 * are looked through. A control with a window of its own stays the element Windows makes of that
 * window; the view's provider adds its name and its place among the others. */
#include "win32_access.h"
#include <float.h>
#include <math.h>
#include <stddef.h>

BnUia bn_uia;

/* ---- numbers of UI Automation ---- */

enum {
    TYPE_BUTTON = 50000, TYPE_CHECKBOX = 50002, TYPE_COMBOBOX = 50003, TYPE_EDIT = 50004, TYPE_LINK = 50005,
    TYPE_IMAGE = 50006, TYPE_LIST_ITEM = 50007, TYPE_LIST = 50008, TYPE_MENU = 50009, TYPE_MENU_BAR = 50010,
    TYPE_MENU_ITEM = 50011, TYPE_PROGRESS = 50012, TYPE_RADIO = 50013, TYPE_SCROLL_BAR = 50014, TYPE_SLIDER = 50015, TYPE_SPINNER = 50016, TYPE_STATUS = 50017,
    TYPE_TABS = 50018, TYPE_TAB = 50019, TYPE_TEXT = 50020, TYPE_TOOLBAR = 50021, TYPE_TOOLTIP = 50022,
    TYPE_TREE = 50023, TYPE_TREE_ITEM = 50024, TYPE_GROUP = 50026, TYPE_GRID = 50028, TYPE_DATA = 50029,
    TYPE_DOCUMENT = 50030, TYPE_PANE = 50033, TYPE_HEADER = 50035, TYPE_TABLE = 50036, TYPE_SEPARATOR = 50038
};
enum {
    PATTERN_INVOKE = 10000, PATTERN_SELECTION = 10001, PATTERN_VALUE = 10002, PATTERN_RANGE = 10003,
    PATTERN_SCROLL = 10004, PATTERN_EXPAND = 10005, PATTERN_GRID = 10006, PATTERN_GRID_ITEM = 10007,
    PATTERN_ITEM = 10010, PATTERN_TABLE = 10012, PATTERN_TABLE_ITEM = 10013, PATTERN_TEXT = 10014,
    PATTERN_TOGGLE = 10015, PATTERN_SCROLL_ITEM = 10017
};
enum {
    IS_TYPE = 30003, IS_TYPE_NAME = 30004, IS_NAME = 30005, IS_FOCUSED = 30008, IS_FOCUSABLE = 30009,
    IS_ENABLED = 30010, IS_ID = 30011, IS_HELP = 30013, IS_CONTROL = 30016, IS_CONTENT = 30017, IS_PASSWORD = 30019,
    IS_OFFSCREEN = 30022, IS_ORIENTATION = 30023, IS_FRAMEWORK = 30024, IS_REQUIRED = 30025, IS_VALUE = 30045, IS_RANGE = 30047, IS_EXPANDED = 30070,
    IS_SELECTED = 30079, IS_TOGGLED = 30086, IS_WEB_STATES = 30102, IS_VALID = 30103, IS_CONTROLLER_FOR = 30104, IS_DESCRIBED_BY = 30105,
    IS_LIVE = 30135, IS_POSITION = 30152, IS_COUNT = 30153, IS_LEVEL = 30154, IS_LANDMARK = 30157,
    IS_LANDMARK_NAME = 30158, IS_DESCRIPTION = 30159, IS_HEADING = 30173, IS_DIALOG = 30174
};
enum {
    DID_FOCUS = 20005, DID_INVOKE = 20009, DID_SELECT = 20012, DID_SELECT_TEXT = 20014, DID_CHANGE_TEXT = 20015,
    DID_ALERT = 20023, DID_CHANGE_LIVE = 20024
};
enum { LANDMARK_CUSTOM = 80000, LANDMARK_FORM = 80001, LANDMARK_NAVIGATION = 80003, LANDMARK_SEARCH = 80004, HEADING_1 = 80051 };
enum { ROOT_OBJECT = -25, APPEND_ID = 3 };

/* ---- the object ---- */

/* IRawElementProviderSimple2, which not every toolchain has: the first one and a way to ask for a menu. */
typedef struct BnSimple2 BnSimple2;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(BnSimple2 *me, REFIID id, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(BnSimple2 *me);
    ULONG (STDMETHODCALLTYPE *Release)(BnSimple2 *me);
    HRESULT (STDMETHODCALLTYPE *get_ProviderOptions)(BnSimple2 *me, enum ProviderOptions *out);
    HRESULT (STDMETHODCALLTYPE *GetPatternProvider)(BnSimple2 *me, PATTERNID id, IUnknown **out);
    HRESULT (STDMETHODCALLTYPE *GetPropertyValue)(BnSimple2 *me, PROPERTYID id, VARIANT *out);
    HRESULT (STDMETHODCALLTYPE *get_HostRawElementProvider)(BnSimple2 *me, IRawElementProviderSimple **out);
    HRESULT (STDMETHODCALLTYPE *ShowContextMenu)(BnSimple2 *me);
} BnSimple2Vtbl;
struct BnSimple2 { BnSimple2Vtbl *lpVtbl; };

#define INTERFACES(X) \
    X(IRawElementProviderSimple, simple, 0xd6dd68d1, 0x86fd, 0x4332, 0x86, 0x66, 0x9a, 0xbe, 0xde, 0xa2, 0xd2, 0x4c) \
    X(IRawElementProviderFragment, fragment, 0xf7063da8, 0x8359, 0x439c, 0x92, 0x97, 0xbb, 0xc5, 0x29, 0x9a, 0x7d, 0x87) \
    X(IRawElementProviderFragmentRoot, root, 0x620ce2a5, 0xab8f, 0x40a9, 0x86, 0xcb, 0xde, 0x3c, 0x75, 0x59, 0x9b, 0x58) \
    X(IRawElementProviderHwndOverride, over, 0x1d5df27c, 0x8947, 0x4425, 0xb8, 0xd9, 0x79, 0x78, 0x7b, 0xb4, 0x60, 0xb8) \
    X(IInvokeProvider, invoke, 0x54fcb24b, 0xe18e, 0x47a2, 0xb4, 0xd3, 0xec, 0xcb, 0xe7, 0x75, 0x99, 0xa2) \
    X(IToggleProvider, toggle, 0x56d00bd0, 0xc4f4, 0x433c, 0xa8, 0x36, 0x1a, 0x52, 0xa5, 0x7e, 0x08, 0x92) \
    X(IExpandCollapseProvider, expand, 0xd847d3a5, 0xcab0, 0x4a98, 0x8c, 0x32, 0xec, 0xb4, 0x5c, 0x59, 0xad, 0x24) \
    X(ISelectionItemProvider, item, 0x2acad808, 0xb2d4, 0x452d, 0xa4, 0x07, 0x91, 0xff, 0x1a, 0xd1, 0x67, 0xb2) \
    X(ISelectionProvider, selection, 0xfb8b03af, 0x3bdf, 0x48d4, 0xbd, 0x36, 0x1a, 0x65, 0x79, 0x3b, 0xe1, 0x68) \
    X(IRangeValueProvider, range, 0x36dc7aef, 0x33e6, 0x4691, 0xaf, 0xe1, 0x2b, 0xe7, 0x27, 0x4b, 0x3d, 0x33) \
    X(IValueProvider, value, 0xc7935180, 0x6fb3, 0x4201, 0xb1, 0x74, 0x7d, 0xf7, 0x3a, 0xdb, 0xf6, 0x4a) \
    X(IScrollProvider, scroll, 0xb38b8077, 0x1fc3, 0x42a5, 0x8c, 0xae, 0xd4, 0x0c, 0x22, 0x15, 0x05, 0x5a) \
    X(IScrollItemProvider, reveal, 0x2360c714, 0x4bf1, 0x4b26, 0xba, 0x65, 0x9b, 0x21, 0x31, 0x61, 0x27, 0xeb) \
    X(IGridProvider, grid, 0xb17d6187, 0x0907, 0x464b, 0xa1, 0x68, 0x0e, 0xf1, 0x7a, 0x15, 0x72, 0xb1) \
    X(IGridItemProvider, cell, 0xd02541f1, 0xfb81, 0x4d64, 0xae, 0x32, 0xf5, 0x20, 0xf8, 0xa6, 0xdb, 0xd1) \
    X(ITableProvider, table, 0x9c860395, 0x97b3, 0x490a, 0xb5, 0x2a, 0x85, 0x8c, 0xc2, 0x2a, 0xf1, 0x66) \
    X(ITableItemProvider, header, 0xb9734fa6, 0x771f, 0x4d78, 0x9c, 0x90, 0x25, 0x17, 0x99, 0x93, 0x49, 0xcd) \
    X(BnSimple2, simple2, 0xa0a839a9, 0x8da1, 0x4a82, 0x80, 0x6a, 0x8e, 0x0d, 0x44, 0xe7, 0x9f, 0x56)

typedef struct { int type, landmark; uint8_t flags; const WCHAR *name; } Part;
enum { CONTENT = 1 /* belongs to the name of a button around it */, FOLDS = 2 /* its name is what is in it */ };

/* What was last told of an element, to find out what has changed. */
typedef struct {
    const Part *part;
    WCHAR *name, *help, *value, *states;
    double range;
    int toggled, expanded, selected, enabled, valid, from, to, links;
    uint32_t text; /* a number for the text that it draws, 0 without one */
} Told;

struct BnProvider {
#define X(Type, name, ...) Type name;
    INTERFACES(X)
#undef X
    LONG count;
    BnView *view; /* NULL for the window, and once the view has gone */
    int link;     /* the number of a link in the text of `view`, or 0 for the view itself */
    BOOL window;
    Told told;
};

#define SELF(name, i) ((BnProvider *)(void *)((char *)(i) - offsetof(BnProvider, name)))

static HRESULT query(BnProvider *p, REFIID id, void **out) {
    static const GUID unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
#define X(Type, name, a, b, c, ...) static const GUID id_##name = {a, b, c, {__VA_ARGS__}};
    INTERFACES(X)
#undef X
    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualIID(id, &unknown)) *out = &p->simple;
#define X(Type, name, ...) else if (IsEqualIID(id, &id_##name)) *out = &p->name;
    INTERFACES(X)
#undef X
    /* Only the window has the elements in it, and only the others have something to do. */
    if (*out == &p->root || *out == &p->over) { if (!p->window) *out = NULL; }
    else if (*out && p->window && *out != &p->simple && *out != &p->simple2 && *out != &p->fragment) *out = NULL;
    else if (*out && p->link && *out != &p->simple && *out != &p->simple2 && *out != &p->fragment && *out != &p->invoke && *out != &p->reveal) *out = NULL;
    if (!*out) return E_NOINTERFACE;
    InterlockedIncrement(&p->count);
    return S_OK;
}

static void forget_told(Told *t) {
    free(t->name);
    free(t->help);
    free(t->value);
    free(t->states);
    memset(t, 0, sizeof *t);
}

static ULONG release(BnProvider *p) {
    LONG n = InterlockedDecrement(&p->count);
    if (!n) { forget_told(&p->told); free(p); }
    return (ULONG)n;
}

#define X(Type, name, ...) \
    static HRESULT STDMETHODCALLTYPE name##_query(Type *i, REFIID id, void **out) { return query(SELF(name, i), id, out); } \
    static ULONG STDMETHODCALLTYPE name##_hold(Type *i) { return (ULONG)InterlockedIncrement(&SELF(name, i)->count); } \
    static ULONG STDMETHODCALLTYPE name##_release(Type *i) { return release(SELF(name, i)); }
INTERFACES(X)
#undef X

static BnProvider *make(BnView *v);

/* The provider of a view, or of the window for NULL. It is not counted. */
static BnProvider *provider_of(BnView *v) {
    static BnProvider *window;
    if (!v) return window ? window : (window = make(NULL));
    if (!v->provider) v->provider = make(v);
    return v->provider;
}

/* The provider of a link in the text of a view, counted from 1. */
static BnProvider *link_of(BnView *v, int n) {
    if (n > v->n_links) {
        v->links = realloc(v->links, (size_t)n * sizeof *v->links);
        if (!v->links) abort();
        while (v->n_links < n) {
            BnProvider *p = v->links[v->n_links++] = make(v);
            p->link = v->n_links;
        }
    }
    return v->links[n - 1];
}

/* The element has gone, though somebody may still hold it. */
static void retire(BnProvider *p) {
    p->view = NULL;
    if (p->count > 1 && bn_uia.disconnect) bn_uia.disconnect(&p->simple);
    release(p);
}

BnView *bn_element_view(BnProvider *p) { return p->view; }
void bn_element_hold(BnProvider *p) { InterlockedIncrement(&p->count); }
void bn_element_drop(BnProvider *p) { release(p); }
IRawElementProviderSimple *bn_element_simple(BnProvider *p) { bn_element_hold(p); return &p->simple; }

static BOOL load(void) {
    static BOOL tried;
    if (tried) return bn_uia.answer != NULL;
    tried = TRUE;
    HMODULE m = LoadLibraryExW(L"uiautomationcore.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return FALSE;
    /* Every function there is has its own type; the name says which one it is. */
#define FIND(field, name) *(FARPROC *)(void *)&bn_uia.field = GetProcAddress(m, name)
    FIND(host, "UiaHostProviderFromHwnd");
    FIND(raise, "UiaRaiseAutomationEvent");
    FIND(changed, "UiaRaiseAutomationPropertyChangedEvent");
    FIND(structure, "UiaRaiseStructureChangedEvent");
    FIND(listening, "UiaClientsAreListening");
    FIND(disconnect, "UiaDisconnectProvider");
    FIND(unsupported, "UiaGetReservedNotSupportedValue");
    FIND(notify, "UiaRaiseNotificationEvent");
    if (bn_uia.host && bn_uia.raise && bn_uia.changed && bn_uia.structure && bn_uia.listening && bn_uia.unsupported) FIND(answer, "UiaReturnRawElementProvider");
#undef FIND
    return bn_uia.answer != NULL;
}

/* ---- what a view is ---- */

static const Part hidden_part = {0, 0, 0, NULL};
static const Part search_part = {TYPE_EDIT, 0, 0, L"search box"};
static const Part parts[] = {
    [BN_ROLE_BUTTON] = {TYPE_BUTTON, 0, FOLDS, NULL}, [BN_ROLE_LINK] = {TYPE_LINK, 0, FOLDS, NULL},
    [BN_ROLE_CHECKBOX] = {TYPE_CHECKBOX, 0, FOLDS, NULL}, [BN_ROLE_SWITCH] = {TYPE_BUTTON, 0, FOLDS, L"toggle switch"},
    [BN_ROLE_RADIO] = {TYPE_RADIO, 0, FOLDS, NULL}, [BN_ROLE_RADIO_GROUP] = {TYPE_GROUP, 0, 0, L"radio group"},
    [BN_ROLE_SLIDER] = {TYPE_SLIDER, 0, 0, NULL}, [BN_ROLE_PROGRESS] = {TYPE_PROGRESS, 0, 0, NULL},
    [BN_ROLE_TEXT_FIELD] = {TYPE_EDIT, 0, 0, NULL}, [BN_ROLE_IMAGE] = {TYPE_IMAGE, 0, CONTENT, NULL},
    [BN_ROLE_HEADING] = {TYPE_TEXT, 0, FOLDS | CONTENT, L"heading"}, [BN_ROLE_LIST] = {TYPE_LIST, 0, 0, NULL},
    [BN_ROLE_LIST_ITEM] = {TYPE_LIST_ITEM, 0, FOLDS, NULL}, [BN_ROLE_LISTBOX] = {TYPE_LIST, 0, 0, NULL},
    [BN_ROLE_OPTION] = {TYPE_LIST_ITEM, 0, FOLDS, NULL}, [BN_ROLE_COMBOBOX] = {TYPE_COMBOBOX, 0, 0, NULL},
    [BN_ROLE_MENU] = {TYPE_MENU, 0, 0, NULL}, [BN_ROLE_MENU_BAR] = {TYPE_MENU_BAR, 0, 0, NULL},
    [BN_ROLE_MENU_ITEM] = {TYPE_MENU_ITEM, 0, FOLDS, NULL}, [BN_ROLE_MENU_ITEM_CHECKBOX] = {TYPE_MENU_ITEM, 0, FOLDS, NULL},
    [BN_ROLE_MENU_ITEM_RADIO] = {TYPE_MENU_ITEM, 0, FOLDS, NULL}, [BN_ROLE_TAB] = {TYPE_TAB, 0, FOLDS, NULL},
    [BN_ROLE_TAB_LIST] = {TYPE_TABS, 0, 0, NULL}, [BN_ROLE_TAB_PANEL] = {TYPE_PANE, 0, 0, L"tab panel"},
    [BN_ROLE_DIALOG] = {TYPE_PANE, 0, 0, L"dialog"}, [BN_ROLE_ALERT_DIALOG] = {TYPE_PANE, 0, 0, L"alert dialog"},
    [BN_ROLE_TOOLTIP] = {TYPE_TOOLTIP, 0, FOLDS, NULL}, [BN_ROLE_STATUS] = {TYPE_STATUS, 0, FOLDS | CONTENT, L"status"},
    [BN_ROLE_ALERT] = {TYPE_GROUP, 0, FOLDS, L"alert"}, [BN_ROLE_TABLE] = {TYPE_TABLE, 0, 0, NULL},
    [BN_ROLE_ROW] = {TYPE_DATA, 0, 0, L"row"}, [BN_ROLE_CELL] = {TYPE_DATA, 0, FOLDS, L"cell"},
    [BN_ROLE_COLUMN_HEADER] = {TYPE_HEADER, 0, FOLDS, NULL}, [BN_ROLE_ROW_HEADER] = {TYPE_HEADER, 0, FOLDS, NULL},
    [BN_ROLE_GRID] = {TYPE_GRID, 0, 0, NULL}, [BN_ROLE_TREE] = {TYPE_TREE, 0, 0, NULL},
    [BN_ROLE_TREE_ITEM] = {TYPE_TREE_ITEM, 0, FOLDS, NULL}, [BN_ROLE_TOOLBAR] = {TYPE_TOOLBAR, 0, 0, NULL},
    [BN_ROLE_SEPARATOR] = {TYPE_SEPARATOR, 0, 0, NULL}, [BN_ROLE_GROUP] = {TYPE_GROUP, 0, CONTENT, NULL},
    [BN_ROLE_REGION] = {TYPE_GROUP, LANDMARK_CUSTOM, 0, L"region"}, [BN_ROLE_NAVIGATION] = {TYPE_GROUP, LANDMARK_NAVIGATION, 0, NULL},
    [BN_ROLE_SEARCH] = {TYPE_GROUP, LANDMARK_SEARCH, 0, NULL}, [BN_ROLE_FORM] = {TYPE_GROUP, LANDMARK_FORM, 0, L"form"},
    [BN_ROLE_DOCUMENT] = {TYPE_DOCUMENT, 0, 0, NULL}, [BN_ROLE_CODE] = {TYPE_TEXT, 0, CONTENT, L"code"},
    [BN_ROLE_FIGURE] = {TYPE_GROUP, 0, 0, L"figure"}, [BN_ROLE_METER] = {TYPE_PROGRESS, 0, 0, L"meter"},
    [BN_ROLE_SPIN_BUTTON] = {TYPE_SPINNER, 0, 0, NULL}, [BN_ROLE_IMAGE_BUTTON] = {TYPE_BUTTON, 0, FOLDS, NULL},
    [BN_ROLE_KEYBOARD_KEY] = {TYPE_BUTTON, 0, FOLDS, L"key"}, [BN_ROLE_STATIC_TEXT] = {TYPE_TEXT, 0, FOLDS | CONTENT, NULL},
    [BN_ROLE_SUMMARY] = {TYPE_GROUP, 0, 0, L"summary"}, [BN_ROLE_SCROLL_BAR] = {TYPE_SCROLL_BAR, 0, 0, NULL},
    [BN_ROLE_TIMER] = {TYPE_TEXT, 0, FOLDS | CONTENT, L"timer"}, [BN_ROLE_ROW_GROUP] = {TYPE_GROUP, 0, 0, L"row group"}};
static const Part text_part = {TYPE_TEXT, 0, CONTENT, NULL}, pane_part = {TYPE_PANE, 0, 0, NULL}, spinner_part = {TYPE_PROGRESS, 0, 0, L"busy indicator"};

static BOOL some(const WCHAR *s) { return s && *s; }
/* A text with links in it is pressed at those only. */
static BOOL can_press(const BnView *v) { return v->wants & BN_WANTS_PRESS && !(v->para && bn_para_has_link(v->para, NULL)); }

/* NULL for a plain container. */
static const Part *part_of(const BnView *v) {
    static const uint8_t controls[] = {[BN_BUTTON] = BN_ROLE_BUTTON, [BN_CHECKBOX] = BN_ROLE_CHECKBOX, [BN_SWITCH] = BN_ROLE_SWITCH, [BN_SLIDER] = BN_ROLE_SLIDER, [BN_PROGRESS] = BN_ROLE_PROGRESS};
    /* Of a window with something modal open, only that is there. */
    if (v->hidden || v->look.hidden || (v->parent == bn_host.stage && v->parent && !bn_is_reached(v))) return &hidden_part;
    if (v->skipped) return NULL;
    if (v->control) return v->control->kind < ARRAYSIZE(controls) ? &parts[controls[v->control->kind]] : &spinner_part;
    if (v->edit) return v->role == BN_ROLE_COMBOBOX ? &parts[BN_ROLE_COMBOBOX] : v->role == BN_ROLE_SEARCH || bn_edit_search(v) ? &search_part : &parts[BN_ROLE_TEXT_FIELD];
    if (v->role && v->role < ARRAYSIZE(parts)) return &parts[v->role];
    if (v->kind == BN_KIND_TEXT) return &text_part;
    if (can_press(v)) return &parts[BN_ROLE_BUTTON];
    if (v->one && !some(v->label)) return &parts[BN_ROLE_GROUP];
    if (some(v->label)) return &parts[v->kind == BN_KIND_IMAGE || v->kind == BN_KIND_CANVAS ? BN_ROLE_IMAGE : BN_ROLE_GROUP];
    if (v->kind == BN_KIND_SCROLL) return &pane_part;
    return v->wants & BN_FOCUSABLE || v->live ? &parts[BN_ROLE_GROUP] : NULL;
}

/* The links in a text are elements in it. */
static int links_of(const BnView *v) {
    const Part *p = v->para ? part_of(v) : NULL;
    return p && p->type == TYPE_TEXT ? bn_para_links(v->para, -1, NULL, NULL) : 0;
}

/* Whether the name of an element is what is in it: 3 if the app wants it read as one, 2 if it is one thing to press or to choose, 1 if
 * texts with links in it are still elements of their own. */
static int toggled(const BnView *v);
static int selected(const BnView *v);
static int folds(const BnView *v) {
    const Part *p = v ? part_of(v) : NULL;
    if (p && v->one) return 3;
    if (!p || !(p->flags & FOLDS)) return 0;
    return v->control || can_press(v) || toggled(v) >= 0 || selected(v) >= 0 || p->type == TYPE_BUTTON || p->type == TYPE_LINK ? 2 : 1;
}
static BOOL folded(const BnView *v, const Part *p, int folding) { return folding == 3 || (p->flags & CONTENT && folding > (links_of(v) > 0)); }

/* The element a view belongs to: itself or the one it is folded into; NULL for the window. */
static BnView *exposed(BnView *v, BOOL *hidden) {
    if (!v || v == bn_host.stage) return NULL;
    BnView *up = exposed(v->parent, hidden);
    const Part *p = part_of(v);
    if (*hidden || p == &hidden_part) { *hidden = TRUE; return NULL; }
    return !p || folded(v, p, folds(up)) ? up : v;
}
static BnView *element_of(BnView *v) {
    BOOL hidden = FALSE;
    return exposed(v, &hidden);
}

/* The first element from `v` on among its siblings, or the last one going back. */
static BnView *first_from(BnView *v, int folding, BOOL back) {
    for (; v; v = back ? v->prev : v->next) {
        const Part *p = part_of(v);
        if (p && p != &hidden_part && !folded(v, p, folding)) return v;
        BnView *in = p ? NULL : first_from(back ? v->last : v->first, folding, back);
        if (in) return in;
    }
    return NULL;
}
static BnView *beside(BnView *v, BOOL back) {
    BnView *up = element_of(v->parent), *end = up ? up : bn_host.stage;
    int folding = folds(up);
    for (; v && v != end; v = v->parent) {
        BnView *found = first_from(back ? v->prev : v->next, folding, back);
        if (found) return found;
    }
    return NULL;
}

/* The view after `v` in `under`, past what is in `v`. */
static BnView *past(BnView *v, const BnView *under) {
    while (v != under && !v->next) v = v->parent;
    return v == under ? NULL : v->next;
}

/* The next of the views in `under` that fit, after `last` or from the start. It does not look inside of
 * those. */
static BnView *next_fit(BnView *under, BnView *last, BOOL (*fits)(const BnView *v)) {
    for (BnView *v = last ? past(last, under) : under->first; v;) {
        BOOL there = part_of(v) != &hidden_part;
        if (there && fits(v)) return v;
        v = there ? bn_next_in_tree(v, under) : past(v, under);
    }
    return NULL;
}
static int count_of(BnView *under, BOOL (*fits)(const BnView *v)) {
    int n = 0;
    for (BnView *v = NULL; (v = next_fit(under, v, fits)) != NULL;) n++;
    return n;
}
static BnView *nth(BnView *under, BOOL (*fits)(const BnView *v), int n) {
    BnView *v = next_fit(under, NULL, fits);
    while (v && n-- > 0) v = next_fit(under, v, fits);
    return v;
}

/* ---- names and states ---- */

typedef struct { WCHAR *p; size_t len; } Words;
enum { LONGEST = 1000 };

static void say(Words *w, const WCHAR *s) {
    while (iswspace(*s)) s++;
    size_t n = wcslen(s);
    while (n && iswspace(s[n - 1])) n--;
    if (!n) return;
    w->p = realloc(w->p, (w->len + n + 2) * sizeof *w->p);
    if (!w->p) abort();
    if (w->len) w->p[w->len++] = L' ';
    memcpy(w->p + w->len, s, n * sizeof *s);
    w->len += n;
    w->p[w->len] = 0;
}

static void say_content(BnView *v, Words *w, BOOL all) {
    for (v = v->first; v && w->len < LONGEST; v = v->next) {
        const Part *p = part_of(v);
        if (p == &hidden_part || (p && !all && !(p->flags & CONTENT))) continue;
        if (some(v->label)) say(w, v->label);
        else if (v->para) say(w, bn_para_text(v->para));
        else say_content(v, w, all);
    }
}

/* What the element is called, or NULL. The caller frees it. */
static WCHAR *name_of(BnView *v) {
    const WCHAR *s = some(v->label) ? v->label : v->para ? bn_para_text(v->para) : v->edit ? bn_edit_hint(v) : v->control ? v->control->label : NULL;
    if (some(s)) return _wcsdup(s);
    Words w = {NULL, 0};
    if (folds(v)) say_content(v, &w, v->one);
    return w.p;
}

static WCHAR *link_name(const BnView *v, int n) {
    UINT32 from = 0, to = 0;
    Words w = {NULL, 0};
    if (bn_para_links(v->para, n, &from, &to) < n) return NULL;
    WCHAR *s = bn_alloc((to - from + 1) * sizeof *s);
    memcpy(s, bn_para_text(v->para) + from, (to - from) * sizeof *s);
    say(&w, s);
    free(s);
    return w.p;
}

/* 0 off, 1 on, 2 in between, -1 for what cannot be checked or stay pressed. A radio button is selected
 * instead. */
static int toggled(const BnView *v) {
    if (v->control) return v->control->kind == BN_CHECKBOX || v->control->kind == BN_SWITCH ? v->control->value != 0 : -1;
    return v->role == BN_ROLE_RADIO ? -1 : (int)(v->pressed ? v->pressed : v->checked) - 1;
}
static int expanded(const BnView *v) { return (int)v->expanded - 1; }
/* 0 no, 1 yes, -1 for what cannot be selected. */
static int selected(const BnView *v) {
    if (v->selected) return v->selected == 2;
    if (v->role == BN_ROLE_RADIO) return v->checked == 2;
    return v->role == BN_ROLE_TAB || v->role == BN_ROLE_OPTION ? 0 : -1;
}
/* The actions of an app that a screen reader can ask for here. There is no word for others. */
enum { ACTIVATE = 1, INCREMENT = 2, DECREMENT = 4, EXPAND = 8, COLLAPSE = 16 };
static const struct { uint8_t act; const char *name; } acts[] = {
    {ACTIVATE, "activate"}, {INCREMENT, "increment"}, {DECREMENT, "decrement"}, {EXPAND, "expand"}, {COLLAPSE, "collapse"}};

/* Leaves it to the app if that offers this. */
static BOOL act(BnView *v, uint8_t which) {
    if (!(v->acts & which) || !bn_enabled(v) || v->disabled || !bn_is_reached(v)) return FALSE;
    for (size_t i = 0; i < ARRAYSIZE(acts); i++) {
        BnEvent e = {.kind = BN_EV_ACTION, .id = v->id, .text = acts[i].name};
        if (acts[i].act == which) bn_push(e);
    }
    return TRUE;
}

static BOOL is_selected(const BnView *v) { return selected(v) == 1; }
static BOOL enabled(const BnView *v) { return !v->disabled && bn_enabled(v); }

/* The number of a slider and the like, FALSE for what has none. */
typedef struct { double now, lo, hi; BOOL fixed; } Range;
static BOOL range_of(const BnView *v, Range *r) {
    const BnControlBox *c = v->control;
    memset(r, 0, sizeof *r);
    r->hi = r->fixed = 1;
    if (c && c->kind == BN_PROGRESS && c->value >= 0) { r->now = c->value; return TRUE; }
    if (c && c->kind != BN_SLIDER) return FALSE;
    if (!c && !v->ranged) return FALSE;
    r->now = c ? c->value : v->now;
    r->lo = c ? c->lo : v->min;
    r->hi = c ? c->hi : v->max;
    /* One that draws itself hears of it as a key. */
    /* An end that is open is as far away as a number can be. */
    if (isinf(r->lo)) r->lo = r->lo < 0 ? -DBL_MAX : DBL_MAX;
    if (isinf(r->hi)) r->hi = r->hi < 0 ? -DBL_MAX : DBL_MAX;
    r->fixed = !enabled(v) || v->read_only || !bn_is_reached(v) || (!c && !(v->acts & (INCREMENT | DECREMENT)) && (v->role == BN_ROLE_PROGRESS || v->role == BN_ROLE_METER || !(v->wants & BN_WANTS_KEYS)));
    return TRUE;
}
static BOOL has_range(const BnView *v) { Range r; return range_of(v, &r); }

/* The part of a range that a step goes. */
static double step_of(const Range *r, int parts) { return r->fixed ? 0 : r->lo <= -DBL_MAX || r->hi >= DBL_MAX ? 100.0 / parts : (r->hi - r->lo) / parts; }

/* 1 if it is read when it changes, 2 if at once. */
static int is_live(const BnView *v) { return v->live ? v->live : v->role == BN_ROLE_ALERT ? 2 : v->role == BN_ROLE_STATUS; }

/* What there is no other word for in UI Automation, as browsers tell it. The caller frees it. */
static WCHAR *states_of(const BnView *v) {
    static const WCHAR *const marks[] = {NULL, L"true", L"page", L"step", L"location", L"date", L"time"}, *const opens[] = {NULL, L"menu", L"listbox", L"tree", L"grid", L"dialog"};
    WCHAR *s = bn_alloc(100 * sizeof *s);
    if (v->busy) wcscat(s, L"busy=true;");
    if (v->current && v->current < ARRAYSIZE(marks)) { wcscat(s, L"current="); wcscat(s, marks[v->current]); wcscat(s, L";"); }
    if (v->popup && v->popup < ARRAYSIZE(opens)) { wcscat(s, L"haspopup="); wcscat(s, opens[v->popup]); wcscat(s, L";"); }
    if (v->read_only) wcscat(s, L"readonly=true;");
    if (*s) s[wcslen(s) - 1] = 0;
    return s;
}
static BOOL has_items(const BnView *v) { return v->role == BN_ROLE_LISTBOX || v->role == BN_ROLE_LIST || v->role == BN_ROLE_TAB_LIST || v->role == BN_ROLE_TREE || v->role == BN_ROLE_RADIO_GROUP; }
static BOOL is_table(const BnView *v) { return v->role == BN_ROLE_TABLE || v->role == BN_ROLE_GRID; }
static BOOL is_row(const BnView *v) { return v->role == BN_ROLE_ROW; }
static BOOL is_column(const BnView *v) { return v->role == BN_ROLE_COLUMN_HEADER; }
static BOOL is_row_header(const BnView *v) { return v->role == BN_ROLE_ROW_HEADER; }
static BOOL is_cell(const BnView *v) { return v->role == BN_ROLE_CELL || is_column(v) || is_row_header(v); }

static BnView *above(const BnView *v, BOOL (*fits)(const BnView *v)) {
    BnView *p = v->parent;
    while (p && !fits(p)) p = p->parent;
    return p;
}
static BOOL scrolls(const BnView *v) { return v->kind == BN_KIND_SCROLL; }

/* The number of the view among those of its kind in `in`. */
static int index_in(BnView *in, BOOL (*fits)(const BnView *v), const BnView *v) {
    int i = 0;
    for (BnView *at = NULL; (at = next_fit(in, at, fits)) != NULL; i++) if (at == v) return i;
    return -1;
}

/* Which one of its like a view is, from 1, and how many there are, where the app has not said so. */
static BOOL is_item(const BnView *v) {
    return v->role == BN_ROLE_LIST_ITEM || v->role == BN_ROLE_OPTION || v->role == BN_ROLE_TAB || v->role == BN_ROLE_RADIO || v->role == BN_ROLE_MENU_ITEM || v->role == BN_ROLE_MENU_ITEM_CHECKBOX || v->role == BN_ROLE_MENU_ITEM_RADIO;
}
static BOOL holds_items(const BnView *v) { return has_items(v) || v->role == BN_ROLE_MENU || v->role == BN_ROLE_MENU_BAR; }
static int place_of(const BnView *v, BOOL all) {
    if (all ? v->count : v->position) return (int)min(all ? v->count : v->position, 0x7fffffff);
    BnView *in = v->position || v->count || !is_item(v) ? NULL : above(v, holds_items);
    return !in ? 0 : all ? count_of(in, is_item) : index_in(in, is_item, v) + 1;
}

/* What the keys act on: often a part of what has the focus, such as the option of a combobox. */
static uint64_t reads_from; /* where the app sent a screen reader, until the keys go elsewhere */
static BnView *focused_element(void) {
    BnView *to = reads_from ? bn_find(reads_from) : NULL;
    if (to && (to = element_of(to)) != NULL) return to;
    BnView *v = bn_host.focus, *part = v && v->active_part ? bn_find(v->active_part) : NULL, *e = part ? element_of(part) : NULL;
    return e ? e : element_of(v);
}

/* What a field says: its text, or a dot for each character of a password. */
static WCHAR *value_of(BnView *v) {
    int len;
    if (v->edit) return bn_edit_plain(v, &len);
    return some(v->value) ? _wcsdup(v->value) : NULL;
}

/* ---- places ---- */

/* The part of the view that shows, in the window. */
static BnBox showing(const BnView *v, int link) {
    BnRect f = bn_view_frame(v);
    BnBox own = {0, 0, f.w, f.h};
    if (link) {
        UINT32 from = 0, to = 0;
        BnBox in = bn_view_inside(v);
        bn_para_links(v->para, link, &from, &to);
        own = bn_para_box(v->para, in.right - in.left, from, to);
        own.left += in.left; own.right += in.left; own.top += in.top; own.bottom += in.top;
    }
    BnBox b = bn_box_of(bn_view_world(v), own);
    BnBox window = {0, 0, (float)bn_host.width / bn_host.scale, (float)bn_host.height / bn_host.scale};
    b = bn_overlap(b, window);
    for (const BnView *p = v->parent; p && p != bn_host.stage && !bn_empty(b); p = p->parent) {
        if (p->kind != BN_KIND_SCROLL && !p->look.clip) continue;
        f = bn_view_frame(p);
        BnBox room = {0, 0, f.w, f.h};
        b = bn_overlap(b, bn_box_of(bn_view_world(p), room));
    }
    return b;
}

static BOOL window_shown(const BnView *v) { return v->control && v->control->window && v->control->shown && !v->control->own; }
/* The window an element stands for, if any. */
static HWND window_of(const BnProvider *p) {
    if (p->window) return bn_host.window;
    return p->view && window_shown(p->view) ? p->view->control->window : NULL;
}

static BOOL gone(const BnProvider *p) { return p->window ? !bn_host.window : !p->view || (p->link && p->link > links_of(p->view)); }

/* ---- answers ---- */

static VARIANT nothing(void) { VARIANT v; VariantInit(&v); return v; }
static VARIANT number(int n) { VARIANT v = nothing(); V_VT(&v) = VT_I4; V_I4(&v) = n; return v; }
static VARIANT real(double n) { VARIANT v = nothing(); V_VT(&v) = VT_R8; V_R8(&v) = n; return v; }
static VARIANT truth(BOOL b) { VARIANT v = nothing(); V_VT(&v) = VT_BOOL; V_BOOL(&v) = b ? VARIANT_TRUE : VARIANT_FALSE; return v; }
static VARIANT words(const WCHAR *s) {
    VARIANT v = nothing();
    if (some(s)) { V_VT(&v) = VT_BSTR; V_BSTR(&v) = SysAllocString(s); }
    return v;
}
static VARIANT words_of(WCHAR *own) { VARIANT v = words(own); free(own); return v; }

/* An element that another one names, in an array as Windows wants it. */
static VARIANT element(uint64_t id) {
    BnView *v = id ? bn_find(id) : NULL;
    VARIANT a = nothing();
    if (v) v = element_of(v);
    SAFEARRAY *all = v ? SafeArrayCreateVector(VT_UNKNOWN, 0, 1) : NULL;
    LONG at = 0;
    if (!all) return a;
    SafeArrayPutElement(all, &at, (IUnknown *)&provider_of(v)->simple);
    V_VT(&a) = VT_ARRAY | VT_UNKNOWN;
    V_ARRAY(&a) = all;
    return a;
}

static HRESULT give(BnProvider *p, IRawElementProviderFragment **out) {
    InterlockedIncrement(&p->count);
    *out = &p->fragment;
    return S_OK;
}
static HRESULT give_simple(BnView *v, IRawElementProviderSimple **out) {
    *out = v ? bn_element_simple(provider_of(v)) : NULL;
    return S_OK;
}

/* All views in `under` that fit, as an array of elements. */
static HRESULT give_all(BnView *under, BOOL (*fits)(const BnView *v), SAFEARRAY **out) {
    *out = SafeArrayCreateVector(VT_UNKNOWN, 0, under ? (ULONG)count_of(under, fits) : 0);
    if (!*out) return E_OUTOFMEMORY;
    LONG i = 0;
    for (BnView *v = NULL; under && (v = next_fit(under, v, fits)) != NULL; i++) SafeArrayPutElement(*out, &i, (IUnknown *)&provider_of(v)->simple);
    return S_OK;
}

/* Presses, as a click would. */
static HRESULT press(BnView *v) {
    if (!enabled(v)) return BN_E_NOT_ENABLED;
    if (act(v, ACTIVATE)) return S_OK;
    return (v->control ? bn_is_reached(v) && bn_control_press(v) : bn_press(v)) ? S_OK : BN_E_NOT_SUPPORTED;
}

static HRESULT STDMETHODCALLTYPE get_options(IRawElementProviderSimple *i, enum ProviderOptions *out) {
    BnProvider *p = SELF(simple, i);
    int o = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
    if (!p->window && window_of(p)) o |= ProviderOptions_OverrideProvider;
    *out = (enum ProviderOptions)o;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_pattern(IRawElementProviderSimple *i, PATTERNID id, IUnknown **out) {
    BnProvider *p = SELF(simple, i);
    *out = NULL;
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    BnView *v = p->view;
    if (!v) return S_OK;
    void *found = NULL;
    if (p->link && id != PATTERN_INVOKE && id != PATTERN_SCROLL_ITEM) return S_OK;
    switch (id) {
    /* An item of a menu can be invoked as well as checked. */
    case PATTERN_INVOKE: if (p->link || (v->control ? v->control->kind == BN_BUTTON : (can_press(v) || v->acts & ACTIVATE) && (toggled(v) < 0 || part_of(v)->type == TYPE_MENU_ITEM))) found = &p->invoke; break;
    case PATTERN_TOGGLE: if (toggled(v) >= 0) found = &p->toggle; break;
    case PATTERN_EXPAND: if (expanded(v) >= 0 || v->acts & (EXPAND | COLLAPSE)) found = &p->expand; break;
    case PATTERN_ITEM: if (selected(v) >= 0) found = &p->item; break;
    case PATTERN_SELECTION: if (has_items(v)) found = &p->selection; break;
    case PATTERN_RANGE: if (has_range(v)) found = &p->range; break;
    case PATTERN_VALUE: if (v->edit || some(v->value)) found = &p->value; break;
    case PATTERN_SCROLL: if (scrolls(v)) found = &p->scroll; break;
    case PATTERN_SCROLL_ITEM: if (above(v, scrolls)) found = &p->reveal; break;
    case PATTERN_GRID: if (is_table(v)) found = &p->grid; break;
    case PATTERN_TABLE: if (is_table(v)) found = &p->table; break;
    case PATTERN_GRID_ITEM: if (is_cell(v) && above(v, is_row) && above(v, is_table)) found = &p->cell; break;
    case PATTERN_TABLE_ITEM: if (is_cell(v) && above(v, is_row) && above(v, is_table)) found = &p->header; break;
    case PATTERN_TEXT: if (v->edit || v->drawn_text) *out = (IUnknown *)bn_text_provider(p); return S_OK;
    default: break;
    }
    if (found) { InterlockedIncrement(&p->count); *out = found; }
    return S_OK;
}

static VARIANT property(BnView *v, PROPERTYID id) {
    const Part *p = part_of(v);
    WCHAR text[24];
    if (!p) p = &parts[BN_ROLE_GROUP];
    switch (id) {
    case IS_TYPE: return number(p->type);
    case IS_TYPE_NAME: return words(p->name);
    case IS_NAME: return words_of(name_of(v));
    case IS_HELP: {
        /* Not every screen reader asks which element describes this one. */
        BnView *more = !some(v->hint) && v->described_by ? bn_find(v->described_by) : NULL;
        return more ? words_of(name_of(more)) : words(v->hint);
    }
    case IS_ID: if (some(v->test_id)) return words(v->test_id); _ui64tow(v->id, text, 10); return words(text);
    case IS_DESCRIPTION: return some(v->description) ? words(v->description) : nothing();
    case IS_ENABLED: return truth(enabled(v));
    case IS_FOCUSABLE: return truth(bn_can_focus(v) || focused_element() == v);
    case IS_FOCUSED: return truth(bn_host.has_keys && focused_element() == v);
    case IS_OFFSCREEN: return truth(bn_empty(showing(v, 0)));
    case IS_CONTROL: case IS_CONTENT: return truth(TRUE);
    case IS_PASSWORD: return truth(v->edit && bn_edit_password(v));
    case IS_FRAMEWORK: return words(L"BloodNative");
    case IS_LIVE: return is_live(v) ? number(is_live(v)) : nothing();
    case IS_HEADING: return v->role == BN_ROLE_HEADING ? number(HEADING_1 + (int)min(max(v->level, 1), 9) - 1) : nothing();
    case IS_LEVEL: return v->role == BN_ROLE_TREE_ITEM && v->level ? number((int)v->level) : nothing();
    case IS_POSITION: case IS_COUNT: { int n = place_of(v, id == IS_COUNT); return n > 0 ? number(n) : nothing(); }
    case IS_ORIENTATION: return v->orientation ? number(v->orientation) : nothing();
    case IS_REQUIRED: return truth(v->required);
    case IS_VALID: return truth(!v->invalid);
    case IS_DESCRIBED_BY: return element(v->described_by);
    case IS_CONTROLLER_FOR: return element(v->controls);
    case IS_WEB_STATES: { WCHAR *s = states_of(v); if (*s) return words_of(s); free(s); return nothing(); }
    case IS_LANDMARK: return p->landmark ? number(p->landmark) : nothing();
    case IS_LANDMARK_NAME: return p->landmark ? words(p->name) : nothing();
    case IS_DIALOG: return truth(v->role == BN_ROLE_DIALOG || v->role == BN_ROLE_ALERT_DIALOG);
    default: return nothing();
    }
}

/* The link that has the keys. In a text that takes the focus itself the core knows which one it is, which the
 * host can only tell if there is no other. */
static BnView *focused_link(int *n) {
    BnView *v = bn_link_focus(n);
    if (v) return v;
    v = bn_host.focus;
    if (!v || !v->para || links_of(v) != 1) return NULL;
    *n = 1;
    return v;
}

static VARIANT link_property(BnView *v, int n, PROPERTYID id) {
    WCHAR text[40];
    switch (id) {
    case IS_TYPE: return number(TYPE_LINK);
    case IS_NAME: return words_of(link_name(v, n));
    case IS_ID: _ui64tow(v->id, text, 10); wcscat(text, L"."); _itow(n, text + wcslen(text), 10); return words(text);
    case IS_ENABLED: return truth(enabled(v));
    case IS_FOCUSABLE: return truth(enabled(v));
    case IS_FOCUSED: { int at; return truth(bn_host.has_keys && focused_link(&at) == v && at == n); }
    case IS_OFFSCREEN: return truth(bn_empty(showing(v, n)));
    case IS_CONTROL: case IS_CONTENT: return truth(TRUE);
    case IS_FRAMEWORK: return words(L"BloodNative");
    default: return nothing();
    }
}

static HRESULT STDMETHODCALLTYPE get_property(IRawElementProviderSimple *i, PROPERTYID id, VARIANT *out) {
    BnProvider *p = SELF(simple, i);
    *out = nothing();
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    if (p->link) *out = link_property(p->view, p->link, id);
    else if (p->view) *out = property(p->view, id);
    else if (id == IS_FRAMEWORK) *out = words(L"BloodNative");
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_host(IRawElementProviderSimple *i, IRawElementProviderSimple **out) {
    HWND w = window_of(SELF(simple, i));
    *out = NULL;
    return w ? bn_uia.host(w, out) : S_OK;
}

static HRESULT STDMETHODCALLTYPE get_options2(BnSimple2 *i, enum ProviderOptions *out) { return get_options(&SELF(simple2, i)->simple, out); }
static HRESULT STDMETHODCALLTYPE get_pattern2(BnSimple2 *i, PATTERNID id, IUnknown **out) { return get_pattern(&SELF(simple2, i)->simple, id, out); }
static HRESULT STDMETHODCALLTYPE get_property2(BnSimple2 *i, PROPERTYID id, VARIANT *out) { return get_property(&SELF(simple2, i)->simple, id, out); }
static HRESULT STDMETHODCALLTYPE get_host2(BnSimple2 *i, IRawElementProviderSimple **out) { return get_host(&SELF(simple2, i)->simple, out); }

/* Whoever asks must not wait until the user has chosen something, so the menu opens after this. */
static HRESULT STDMETHODCALLTYPE show_menu(BnSimple2 *i) {
    BnProvider *p = SELF(simple2, i);
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    BnView *v = p->view;
    if (v && !enabled(v)) return BN_E_NOT_ENABLED;
    while (v && v != bn_host.stage && !(v->wants & BN_WANTS_CONTEXT) && !v->edit) v = v->parent;
    if (!v || v == bn_host.stage || !bn_is_reached(v)) return BN_E_NOT_SUPPORTED;
    PostMessageW(bn_host.window, BN_MSG_MENU, 0, (LPARAM)p->view->id);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE navigate(IRawElementProviderFragment *i, enum NavigateDirection to, IRawElementProviderFragment **out) {
    BnProvider *p = SELF(fragment, i);
    *out = NULL;
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    BnView *v = p->view, *up = v && !p->link ? element_of(v->parent) : NULL, *found = NULL;
    /* The links of a text come before what else is in it. */
    int links = v ? links_of(v) : 0;
    switch (to) {
    case NavigateDirection_Parent: return !v ? S_OK : give(provider_of(p->link ? v : up), out);
    case NavigateDirection_FirstChild:
        if (p->link) return S_OK;
        if (links) return give(link_of(v, 1), out);
        found = first_from(v ? v->first : bn_host.stage->first, folds(v), FALSE);
        break;
    case NavigateDirection_LastChild:
        if (p->link) return S_OK;
        found = first_from(v ? v->last : bn_host.stage->last, folds(v), TRUE);
        if (!found && links) return give(link_of(v, links), out);
        break;
    case NavigateDirection_NextSibling:
        if (p->link && p->link < links) return give(link_of(v, p->link + 1), out);
        found = p->link ? first_from(v->first, folds(v), FALSE) : v ? beside(v, FALSE) : NULL;
        break;
    default:
        if (p->link) return p->link > 1 ? give(link_of(v, p->link - 1), out) : S_OK;
        found = v ? beside(v, TRUE) : NULL;
        links = up ? links_of(up) : 0;
        if (!found && links) return give(link_of(up, links), out);
    }
    return found ? give(provider_of(found), out) : S_OK;
}

static HRESULT STDMETHODCALLTYPE get_runtime_id(IRawElementProviderFragment *i, SAFEARRAY **out) {
    BnProvider *p = SELF(fragment, i);
    *out = NULL;
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    /* What has a window has the number of that. */
    if (window_of(p)) return S_OK;
    int id[4] = {APPEND_ID, (int)(uint32_t)p->view->id, (int)(uint32_t)(p->view->id >> 32), p->link};
    LONG len = p->link ? 4 : 3;
    *out = SafeArrayCreateVector(VT_I4, 0, (ULONG)len);
    if (!*out) return E_OUTOFMEMORY;
    for (LONG n = 0; n < len; n++) SafeArrayPutElement(*out, &n, &id[n]);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_bounds(IRawElementProviderFragment *i, struct UiaRect *out) {
    BnProvider *p = SELF(fragment, i);
    memset(out, 0, sizeof *out);
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    if (window_of(p)) return S_OK; /* the window's own */
    BnBox b = showing(p->view, p->link);
    if (bn_empty(b)) return S_OK;
    POINT o = {0, 0};
    ClientToScreen(bn_host.window, &o);
    out->left = o.x + (double)b.left * bn_host.scale;
    out->top = o.y + (double)b.top * bn_host.scale;
    out->width = (double)(b.right - b.left) * bn_host.scale;
    out->height = (double)(b.bottom - b.top) * bn_host.scale;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_embedded(IRawElementProviderFragment *i, SAFEARRAY **out) { (void)i; *out = NULL; return S_OK; }

static HRESULT STDMETHODCALLTYPE set_focus(IRawElementProviderFragment *i) {
    BnProvider *p = SELF(fragment, i);
    if (gone(p)) return BN_E_NOT_AVAILABLE;
    if (p->window) { SetFocus(bn_host.window); return S_OK; }
    if (p->link && bn_focus_link(p->view, p->link)) return S_OK;
    if (p->link || !bn_can_focus(p->view)) return enabled(p->view) ? BN_E_NOT_SUPPORTED : BN_E_NOT_ENABLED;
    bn_reveal(p->view);
    bn_focus(p->view, BN_BY_KEY);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_root(IRawElementProviderFragment *i, IRawElementProviderFragmentRoot **out) {
    *out = NULL;
    if (gone(SELF(fragment, i))) return BN_E_NOT_AVAILABLE;
    BnProvider *w = provider_of(NULL);
    InterlockedIncrement(&w->count);
    *out = &w->root;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE at_point(IRawElementProviderFragmentRoot *i, double x, double y, IRawElementProviderFragment **out) {
    *out = NULL;
    if (gone(SELF(root, i))) return BN_E_NOT_AVAILABLE;
    POINT o = {0, 0};
    ClientToScreen(bn_host.window, &o);
    BnPoint at = {(float)(x - o.x) / bn_host.scale, (float)(y - o.y) / bn_host.scale};
    BnView *v = bn_pick(at.x, at.y, TRUE), *e = element_of(v);
    BnMatrix back;
    if (e && e == v && links_of(v) && bn_invert(bn_view_world(v), &back)) {
        BnBox in = bn_view_inside(v);
        at = bn_apply_to(back, at.x, at.y);
        int n = bn_para_link_under(v->para, at.x - in.left, at.y - in.top);
        if (n) return give(link_of(v, n), out);
    }
    return give(provider_of(e), out);
}

static HRESULT STDMETHODCALLTYPE get_focus(IRawElementProviderFragmentRoot *i, IRawElementProviderFragment **out) {
    *out = NULL;
    if (gone(SELF(root, i))) return BN_E_NOT_AVAILABLE;
    int n;
    BnView *v = focused_link(&n);
    if (v && element_of(v) == v && n <= links_of(v)) return give(link_of(v, n), out);
    v = focused_element();
    return v ? give(provider_of(v), out) : S_OK;
}

/* The view of a control, for one that Windows found by its window. */
static HRESULT STDMETHODCALLTYPE for_window(IRawElementProviderHwndOverride *i, HWND window, IRawElementProviderSimple **out) {
    *out = NULL;
    if (gone(SELF(over, i))) return BN_E_NOT_AVAILABLE;
    BnView *v = bn_host.stage;
    while (v && !(v->control && v->control->window == window)) v = bn_next_in_tree(v, bn_host.stage);
    return v && window ? give_simple(v, out) : S_OK;
}

/* ---- actions and their states ---- */

/* The view of a pattern's object. */
#define VIEW(name) BnView *v = SELF(name, i)->view; if (!v) return BN_E_NOT_AVAILABLE

static HRESULT STDMETHODCALLTYPE invoke(IInvokeProvider *i) {
    VIEW(invoke);
    BnProvider *p = SELF(invoke, i);
    HRESULT hr;
    if (!p->link) hr = press(v);
    else if (gone(p)) hr = BN_E_NOT_AVAILABLE;
    else hr = enabled(v) && bn_press_link(v, bn_para_address(v->para, p->link)) ? S_OK : BN_E_NOT_ENABLED;
    if (hr == S_OK) bn_uia.raise(&p->simple, DID_INVOKE);
    return hr;
}

static HRESULT STDMETHODCALLTYPE toggle(IToggleProvider *i) { VIEW(toggle); return press(v); }
static HRESULT STDMETHODCALLTYPE get_toggled(IToggleProvider *i, enum ToggleState *out) {
    VIEW(toggle);
    *out = (enum ToggleState)max(toggled(v), 0);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE expand(IExpandCollapseProvider *i) { VIEW(expand); return expanded(v) == 1 || act(v, EXPAND) ? S_OK : press(v); }
static HRESULT STDMETHODCALLTYPE collapse(IExpandCollapseProvider *i) { VIEW(expand); return expanded(v) == 0 || act(v, COLLAPSE) ? S_OK : press(v); }
static HRESULT STDMETHODCALLTYPE get_expanded(IExpandCollapseProvider *i, enum ExpandCollapseState *out) {
    VIEW(expand);
    *out = (enum ExpandCollapseState)max(expanded(v), 0);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE item_select(ISelectionItemProvider *i) { VIEW(item); return is_selected(v) ? S_OK : press(v); }
static HRESULT STDMETHODCALLTYPE item_unselect(ISelectionItemProvider *i) {
    VIEW(item);
    if (!is_selected(v)) return S_OK;
    return v->role == BN_ROLE_RADIO || v->role == BN_ROLE_TAB ? BN_E_NOT_SUPPORTED : press(v);
}
static HRESULT STDMETHODCALLTYPE item_is(ISelectionItemProvider *i, BOOL *out) { VIEW(item); *out = is_selected(v); return S_OK; }
static HRESULT STDMETHODCALLTYPE item_of(ISelectionItemProvider *i, IRawElementProviderSimple **out) { *out = NULL; VIEW(item); return give_simple(above(v, has_items), out); }

static HRESULT STDMETHODCALLTYPE get_selection(ISelectionProvider *i, SAFEARRAY **out) { *out = NULL; VIEW(selection); return give_all(v, is_selected, out); }
static HRESULT STDMETHODCALLTYPE can_select_many(ISelectionProvider *i, BOOL *out) {
    VIEW(selection);
    *out = count_of(v, is_selected) > 1;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE must_select(ISelectionProvider *i, BOOL *out) { VIEW(selection); *out = v->role == BN_ROLE_TAB_LIST; return S_OK; }

/* The number of the pattern's object, too. */
#define RANGE VIEW(range); Range r; if (!range_of(v, &r)) return BN_E_NOT_SUPPORTED

static HRESULT STDMETHODCALLTYPE range_set(IRangeValueProvider *i, double x) {
    RANGE;
    if (!enabled(v)) return BN_E_NOT_ENABLED;
    if (r.fixed) return BN_E_NOT_SUPPORTED;
    if (!(x >= r.lo && x <= r.hi)) return E_INVALIDARG;
    if (v->control) bn_control_slide(v, x);
    else if (x != r.now && !act(v, x > r.now ? INCREMENT : DECREMENT)) bn_step(v, x > r.now);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE range_now(IRangeValueProvider *i, double *out) { RANGE; *out = r.now; return S_OK; }
static HRESULT STDMETHODCALLTYPE range_hi(IRangeValueProvider *i, double *out) { RANGE; *out = r.hi; return S_OK; }
static HRESULT STDMETHODCALLTYPE range_lo(IRangeValueProvider *i, double *out) { RANGE; *out = r.lo; return S_OK; }
static HRESULT STDMETHODCALLTYPE range_page(IRangeValueProvider *i, double *out) { RANGE; *out = step_of(&r, 10); return S_OK; }
static HRESULT STDMETHODCALLTYPE range_step(IRangeValueProvider *i, double *out) { RANGE; *out = step_of(&r, 100); return S_OK; }
static HRESULT STDMETHODCALLTYPE range_fixed(IRangeValueProvider *i, BOOL *out) { RANGE; *out = r.fixed; return S_OK; }

static HRESULT STDMETHODCALLTYPE value_set(IValueProvider *i, LPCWSTR text) {
    VIEW(value);
    if (!enabled(v)) return BN_E_NOT_ENABLED;
    if (!v->edit || bn_edit_readonly(v)) return BN_E_NOT_SUPPORTED;
    bn_edit_select_all(v);
    bn_edit_type(v, text ? text : L"");
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE value_get(IValueProvider *i, BSTR *out) {
    *out = NULL;
    VIEW(value);
    WCHAR *s = value_of(v);
    *out = SysAllocString(s ? s : L"");
    free(s);
    return *out ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE value_fixed(IValueProvider *i, BOOL *out) { VIEW(value); *out = !v->edit || bn_edit_readonly(v) || !enabled(v); return S_OK; }

typedef struct { double at[2], room[2], page[2]; } Scrolled;
static Scrolled scrolled(const BnView *v) {
    Scrolled s;
    BnBox in = bn_view_inside(v);
    bn_scroll_room(v, &s.room[0], &s.room[1]);
    s.at[0] = v->at_x; s.at[1] = v->at_y;
    s.page[0] = (double)in.right - in.left; s.page[1] = (double)in.bottom - in.top;
    return s;
}
static HRESULT STDMETHODCALLTYPE scroll_by(IScrollProvider *i, enum ScrollAmount across, enum ScrollAmount down) {
    VIEW(scroll);
    Scrolled s = scrolled(v);
    const enum ScrollAmount by[2] = {across, down};
    double to[2];
    for (int k = 0; k < 2; k++) {
        double page = max(s.page[k] - 40, s.page[k] / 2), step = 0;
        if (by[k] == ScrollAmount_LargeDecrement) step = -page;
        if (by[k] == ScrollAmount_SmallDecrement) step = -40;
        if (by[k] == ScrollAmount_LargeIncrement) step = page;
        if (by[k] == ScrollAmount_SmallIncrement) step = 40;
        if (step != 0 && s.room[k] <= 0) return BN_E_NOT_SUPPORTED;
        to[k] = min(max(s.at[k] + step, 0), max(s.room[k], 0));
    }
    bn_scroll_to(v, to[0], to[1], 0);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE scroll_part(IScrollProvider *i, double across, double down) {
    VIEW(scroll);
    Scrolled s = scrolled(v);
    const double by[2] = {across, down};
    double to[2];
    for (int k = 0; k < 2; k++) {
        if (by[k] != -1 && (by[k] < 0 || by[k] > 100)) return E_INVALIDARG;
        if (by[k] != -1 && s.room[k] <= 0) return BN_E_NOT_SUPPORTED;
        to[k] = by[k] == -1 ? s.at[k] : by[k] / 100 * s.room[k];
    }
    bn_scroll_to(v, to[0], to[1], 0);
    return S_OK;
}
static HRESULT scroll_at(BnView *v, int k, double *out) {
    if (!v) return BN_E_NOT_AVAILABLE;
    Scrolled s = scrolled(v);
    *out = s.room[k] > 0 ? min(max(s.at[k] / s.room[k], 0), 1) * 100 : -1;
    return S_OK;
}
static HRESULT scroll_size(BnView *v, int k, double *out) {
    if (!v) return BN_E_NOT_AVAILABLE;
    Scrolled s = scrolled(v);
    *out = s.room[k] > 0 ? s.page[k] / (s.page[k] + s.room[k]) * 100 : 100;
    return S_OK;
}
static HRESULT scroll_can(BnView *v, int k, BOOL *out) {
    if (!v) return BN_E_NOT_AVAILABLE;
    *out = scrolled(v).room[k] > 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE scroll_at_x(IScrollProvider *i, double *out) { return scroll_at(SELF(scroll, i)->view, 0, out); }
static HRESULT STDMETHODCALLTYPE scroll_at_y(IScrollProvider *i, double *out) { return scroll_at(SELF(scroll, i)->view, 1, out); }
static HRESULT STDMETHODCALLTYPE scroll_size_x(IScrollProvider *i, double *out) { return scroll_size(SELF(scroll, i)->view, 0, out); }
static HRESULT STDMETHODCALLTYPE scroll_size_y(IScrollProvider *i, double *out) { return scroll_size(SELF(scroll, i)->view, 1, out); }
static HRESULT STDMETHODCALLTYPE scroll_can_x(IScrollProvider *i, BOOL *out) { return scroll_can(SELF(scroll, i)->view, 0, out); }
static HRESULT STDMETHODCALLTYPE scroll_can_y(IScrollProvider *i, BOOL *out) { return scroll_can(SELF(scroll, i)->view, 1, out); }

static HRESULT STDMETHODCALLTYPE reveal(IScrollItemProvider *i) { VIEW(reveal); bn_reveal(v); return S_OK; }

/* ---- tables ---- */

static HRESULT STDMETHODCALLTYPE grid_at(IGridProvider *i, int row, int column, IRawElementProviderSimple **out) {
    *out = NULL;
    VIEW(grid);
    BnView *r = row >= 0 ? nth(v, is_row, row) : NULL;
    if (!r || column < 0) return E_INVALIDARG;
    return give_simple(nth(r, is_cell, column), out);
}
static HRESULT STDMETHODCALLTYPE grid_rows(IGridProvider *i, int *out) { VIEW(grid); *out = count_of(v, is_row); return S_OK; }
static HRESULT STDMETHODCALLTYPE grid_columns(IGridProvider *i, int *out) {
    VIEW(grid);
    *out = 0;
    for (BnView *r = NULL; (r = next_fit(v, r, is_row)) != NULL;) { int n = count_of(r, is_cell); *out = max(*out, n); }
    return S_OK;
}

/* The row and the table around a cell. */
#define CELL(name) VIEW(name); BnView *row = above(v, is_row), *table = above(v, is_table); if (!row || !table) return BN_E_NOT_AVAILABLE
static HRESULT STDMETHODCALLTYPE cell_row(IGridItemProvider *i, int *out) { CELL(cell); *out = index_in(table, is_row, row); return S_OK; }
static HRESULT STDMETHODCALLTYPE cell_column(IGridItemProvider *i, int *out) { CELL(cell); *out = index_in(row, is_cell, v); return S_OK; }
static HRESULT STDMETHODCALLTYPE cell_one(IGridItemProvider *i, int *out) { VIEW(cell); *out = 1; return S_OK; }
static HRESULT STDMETHODCALLTYPE cell_table(IGridItemProvider *i, IRawElementProviderSimple **out) { *out = NULL; CELL(cell); return give_simple(table, out); }

static HRESULT STDMETHODCALLTYPE table_side(ITableProvider *i, SAFEARRAY **out) { *out = NULL; VIEW(table); return give_all(v, is_row_header, out); }
static HRESULT STDMETHODCALLTYPE table_top(ITableProvider *i, SAFEARRAY **out) { *out = NULL; VIEW(table); return give_all(v, is_column, out); }
static HRESULT STDMETHODCALLTYPE table_major(ITableProvider *i, enum RowOrColumnMajor *out) { VIEW(table); *out = RowOrColumnMajor_RowMajor; return S_OK; }

static HRESULT STDMETHODCALLTYPE header_side(ITableItemProvider *i, SAFEARRAY **out) { *out = NULL; CELL(header); (void)table; return give_all(row, is_row_header, out); }
static HRESULT STDMETHODCALLTYPE header_top(ITableItemProvider *i, SAFEARRAY **out) {
    *out = NULL;
    CELL(header);
    BnView *h = is_column(v) ? NULL : nth(table, is_column, index_in(row, is_cell, v));
    *out = SafeArrayCreateVector(VT_UNKNOWN, 0, h ? 1 : 0);
    if (!*out) return E_OUTOFMEMORY;
    LONG at = 0;
    if (h) SafeArrayPutElement(*out, &at, (IUnknown *)&provider_of(h)->simple);
    return S_OK;
}

static BnProvider *make(BnView *v) {
#define START(name) name##_query, name##_hold, name##_release
    static IRawElementProviderSimpleVtbl simple = {START(simple), get_options, get_pattern, get_property, get_host};
    static IRawElementProviderFragmentVtbl fragment = {START(fragment), navigate, get_runtime_id, get_bounds, get_embedded, set_focus, get_root};
    static IRawElementProviderFragmentRootVtbl root = {START(root), at_point, get_focus};
    static IRawElementProviderHwndOverrideVtbl over = {START(over), for_window};
    static IInvokeProviderVtbl to_invoke = {START(invoke), invoke};
    static IToggleProviderVtbl to_toggle = {START(toggle), toggle, get_toggled};
    static IExpandCollapseProviderVtbl to_expand = {START(expand), expand, collapse, get_expanded};
    static ISelectionItemProviderVtbl item = {START(item), item_select, item_select, item_unselect, item_is, item_of};
    static ISelectionProviderVtbl selection = {START(selection), get_selection, can_select_many, must_select};
    static IRangeValueProviderVtbl range = {START(range), range_set, range_now, range_fixed, range_hi, range_lo, range_page, range_step};
    static IValueProviderVtbl value = {START(value), value_set, value_get, value_fixed};
    static IScrollProviderVtbl scroll = {START(scroll), scroll_by, scroll_part, scroll_at_x, scroll_at_y, scroll_size_x, scroll_size_y, scroll_can_x, scroll_can_y};
    static IScrollItemProviderVtbl to_reveal = {START(reveal), reveal};
    static IGridProviderVtbl grid = {START(grid), grid_at, grid_rows, grid_columns};
    static IGridItemProviderVtbl cell = {START(cell), cell_row, cell_column, cell_one, cell_one, cell_table};
    static ITableProviderVtbl table = {START(table), table_side, table_top, table_major};
    static BnSimple2Vtbl simple2 = {START(simple2), get_options2, get_pattern2, get_property2, get_host2, show_menu};
    static ITableItemProviderVtbl header = {START(header), header_side, header_top};
    BnProvider *p = bn_alloc(sizeof *p);
    p->simple.lpVtbl = &simple;
    p->fragment.lpVtbl = &fragment;
    p->root.lpVtbl = &root;
    p->over.lpVtbl = &over;
    p->invoke.lpVtbl = &to_invoke;
    p->toggle.lpVtbl = &to_toggle;
    p->expand.lpVtbl = &to_expand;
    p->item.lpVtbl = &item;
    p->selection.lpVtbl = &selection;
    p->range.lpVtbl = &range;
    p->value.lpVtbl = &value;
    p->scroll.lpVtbl = &scroll;
    p->reveal.lpVtbl = &to_reveal;
    p->grid.lpVtbl = &grid;
    p->cell.lpVtbl = &cell;
    p->table.lpVtbl = &table;
    p->header.lpVtbl = &header;
    p->simple2.lpVtbl = &simple2;
    p->count = 1;
    p->view = v;
    p->window = !v;
    return p;
}

/* ---- telling of changes ---- */

static BOOL pending, primed;
/* The element that was last told to have the focus, by when it was born, and which link in it. */
static uint64_t in_focus;
static int link_focus;

static void tell_focus(void) {
    int n = 0;
    BnView *v = bn_host.has_keys ? focused_link(&n) : NULL;
    if (!v || element_of(v) != v || n > links_of(v)) { n = 0; v = bn_host.has_keys ? focused_element() : NULL; }
    if ((v ? v->born : 0) == in_focus && n == link_focus) return;
    in_focus = v ? v->born : 0;
    link_focus = n;
    if (n) { bn_uia.raise(&link_of(v, n)->simple, DID_FOCUS); return; }
    /* Windows itself tells of a window that gets the focus. */
    if (v && !window_shown(v)) bn_uia.raise(&provider_of(v)->simple, DID_FOCUS);
}

void bn_access_changed(void) { pending = TRUE; }

static BOOL differs(const WCHAR *a, const WCHAR *b) { return wcscmp(a ? a : L"", b ? b : L"") != 0; }

static void changed(BnProvider *p, PROPERTYID id, VARIANT was, VARIANT is) {
    bn_uia.changed(&p->simple, id, was, is);
    VariantClear(&was);
    VariantClear(&is);
}

static Told describe(BnView *v, const Part *part) {
    Told t;
    memset(&t, 0, sizeof t);
    t.part = part;
    t.name = name_of(v);
    t.help = some(v->hint) ? _wcsdup(v->hint) : NULL;
    t.value = value_of(v);
    t.states = states_of(v);
    Range r;
    t.range = range_of(v, &r) ? r.now : 0;
    t.toggled = toggled(v);
    t.expanded = expanded(v);
    t.selected = selected(v);
    t.enabled = enabled(v);
    t.valid = !v->invalid;
    if (v->edit) bn_edit_selection(v, &t.from, &t.to);
    if (v->drawn_text) {
        const BnDrawnText *d = v->drawn_text;
        t.from = d->from;
        t.to = d->to;
        t.text = 0x811c9dc5;
        for (int i = 0; i < d->len; i++) t.text = (t.text ^ d->text[i]) * 0x01000193;
        t.text |= 1;
    }
    t.links = links_of(v);
    return t;
}

/* The links in a text that have gone, and those that are called something else now. */
static void compare_links(BnView *v, int links) {
    while (v->n_links > links) retire(v->links[--v->n_links]);
    for (int n = 0; n < v->n_links; n++) {
        Told *t = &v->links[n]->told;
        WCHAR *now = link_name(v, n + 1);
        if (primed && t->name && differs(t->name, now)) changed(v->links[n], IS_NAME, words(t->name), words(now));
        free(t->name);
        t->name = now;
    }
}

/* Compares an element with what was last told of it. Returns whether something in it reads anew. */
static BOOL compare(BnView *v, const Part *part) {
    BnProvider *p = provider_of(v);
    Told now = describe(v, part), was = p->told;
    BOOL fresh = !was.part, reads = fresh || differs(was.name, now.name) || differs(was.value, now.value);
    p->told = now;
    if (primed && !fresh) {
        if (differs(was.name, now.name)) changed(p, IS_NAME, words(was.name), words(now.name));
        if (differs(was.states, now.states)) changed(p, IS_WEB_STATES, words(was.states), words(now.states));
        if (differs(was.help, now.help)) changed(p, IS_HELP, words(was.help), words(now.help));
        if (differs(was.value, now.value)) {
            changed(p, IS_VALUE, words(was.value), words(now.value));
            if (v->edit) bn_uia.raise(&p->simple, DID_CHANGE_TEXT);
        }
        if (was.text && now.text && was.text != now.text) bn_uia.raise(&p->simple, DID_CHANGE_TEXT);
        if ((v->edit || now.text) && (was.from != now.from || was.to != now.to)) bn_uia.raise(&p->simple, DID_SELECT_TEXT);
        if (was.range != now.range) changed(p, IS_RANGE, real(was.range), real(now.range));
        if (was.toggled != now.toggled && now.toggled >= 0) changed(p, IS_TOGGLED, number(max(was.toggled, 0)), number(now.toggled));
        if (was.expanded != now.expanded && now.expanded >= 0) changed(p, IS_EXPANDED, number(max(was.expanded, 0)), number(now.expanded));
        if (was.selected != now.selected && now.selected >= 0) {
            changed(p, IS_SELECTED, truth(was.selected == 1), truth(now.selected == 1));
            if (now.selected == 1) bn_uia.raise(&p->simple, DID_SELECT);
        }
        if (was.enabled != now.enabled) changed(p, IS_ENABLED, truth(was.enabled), truth(now.enabled));
        if (was.valid != now.valid) changed(p, IS_VALID, truth(was.valid), truth(now.valid));
    }
    if (primed && fresh && v->role == BN_ROLE_ALERT) bn_uia.raise(&p->simple, DID_ALERT);
    forget_told(&was);
    return reads;
}

/* Looks at every view from `v` on. Returns whether anything in them reads anew. */
static BOOL look_at(BnView *v, BOOL hidden, int folding, BOOL *structure) {
    BOOL any = FALSE;
    for (; v; v = v->next) {
        const Part *p = part_of(v);
        BOOL gone_now = hidden || p == &hidden_part, is = !gone_now && p && !folded(v, p, folding);
        BOOL was = v->provider && v->provider->told.part, reads = FALSE;
        if (was != is || (is && (v->provider->told.part != p || v->provider->told.links != links_of(v)))) *structure = TRUE;
        if (is) reads = compare(v, p);
        else if (was) forget_told(&v->provider->told);
        compare_links(v, is ? v->provider->told.links : 0);
        reads |= look_at(v->first, gone_now, is ? folds(v) : folding, structure);
        if (primed && reads && !gone_now && is_live(v)) bn_uia.raise(&provider_of(v)->simple, DID_CHANGE_LIVE);
        any |= reads;
    }
    return any;
}

void bn_access_tell(void) {
    BOOL structure = FALSE;
    if (!pending) return;
    pending = FALSE;
    if (!bn_host.stage || !bn_uia.answer || !bn_uia.listening()) { primed = FALSE; return; }
    look_at(bn_host.stage->first, FALSE, 0, &structure);
    int id[1] = {0};
    if (primed && structure) bn_uia.structure(&provider_of(NULL)->simple, StructureChangeType_ChildrenInvalidated, id, 0);
    tell_focus();
    primed = TRUE;
}

/* ---- what the other files call ---- */

static void set_words(WCHAR **at, BnStr s) {
    free(*at);
    *at = s.len ? bn_wide(s.p, s.len) : NULL;
}

static void forget_text(BnView *v) {
    if (!v->drawn_text) return;
    free(v->drawn_text->text);
    free(v->drawn_text->lines);
    free(v->drawn_text);
    v->drawn_text = NULL;
}

/* The place in a text of UTF-16 of so many bytes of the same text in UTF-8. */
static int unit_at(BnStr s, uint64_t byte) {
    int n = (int)min(byte, s.len);
    return n ? MultiByteToWideChar(CP_UTF8, 0, s.p, n, NULL, 0) : 0;
}

static void set_text(BnView *v, const BnAccess *a) {
    forget_text(v);
    if (!a->has_text) return;
    BnDrawnText *d = v->drawn_text = bn_alloc(sizeof *d);
    d->text = bn_wide(a->text.p, a->text.len);
    d->len = (int)wcslen(d->text);
    d->from = min(unit_at(a->text, a->text_from), d->len);
    d->to = min(max(unit_at(a->text, a->text_to), d->from), d->len);
    BnBox caret = {a->text_caret.x, a->text_caret.y, a->text_caret.x + a->text_caret.w, a->text_caret.y + a->text_caret.h};
    d->caret = caret;
    d->lines = bn_alloc((size_t)a->n_lines * sizeof *d->lines);
    BnIn in = a->lines;
    /* From line to line, as counting each from the start would take long for a long text. */
    uint64_t byte = 0;
    int unit = 0;
    for (uint32_t i = 0; i < a->n_lines; i++) {
        BnLine l = bn_line(&in);
        if (in.bad || l.from < byte || l.to < l.from || l.to > a->text.len) break;
        BnStr before = {a->text.p + byte, (uint32_t)(l.from - byte)}, own = {a->text.p + l.from, (uint32_t)(l.to - l.from)};
        BnDrawnLine *to = &d->lines[d->n++];
        to->from = unit + unit_at(before, before.len);
        to->to = unit = to->from + unit_at(own, own.len);
        byte = l.to;
        BnBox box = {l.box.x, l.box.y, l.box.x + l.box.w, l.box.y + l.box.h};
        to->box = box;
    }
}

void bn_access_set(BnView *v, BnAccess a) {
    if (a.role) v->role = a.role;
    v->checked = a.checked;
    v->selected = a.selected;
    v->expanded = a.expanded;
    v->disabled = a.disabled;
    v->hidden = a.hidden;
    v->level = a.level;
    v->pressed = a.pressed;
    v->read_only = a.read_only;
    v->required = a.required;
    v->invalid = a.invalid;
    v->busy = a.busy;
    v->orientation = a.orientation;
    v->ranged = a.ranged;
    v->position = a.position;
    v->count = a.count;
    v->now = a.now;
    v->min = a.min;
    v->max = a.max;
    v->described_by = a.described_by;
    v->controls = a.controls;
    v->active_part = a.active;
    v->skipped = a.skipped;
    v->one = a.one;
    v->live = a.live;
    v->current = a.current;
    v->popup = a.popup;
    set_text(v, &a);
    set_words(&v->label, a.label);
    set_words(&v->hint, a.hint);
    set_words(&v->value, a.value);
    set_words(&v->description, a.description);
    set_words(&v->test_id, a.test_id);
    v->acts = 0;
    for (int i = 0; i < a.n_actions; i++) {
        BnStr name = bn_action(&a.actions).name;
        for (size_t k = 0; k < ARRAYSIZE(acts); k++) if (name.len == strlen(acts[k].name) && memcmp(name.p, acts[k].name, name.len) == 0) v->acts |= acts[k].act;
    }
}

BOOL bn_access_can_announce(void) { return load() && bn_uia.notify; }

void bn_access_announce(BnStr text, BOOL at_once) {
    if (!text.len || !bn_host.window || !bn_access_can_announce() || !bn_uia.listening()) return;
    WCHAR *t = bn_wide(text.p, text.len);
    BSTR s = SysAllocString(t), of = SysAllocString(L"BloodNative");
    /* What is said at once pushes aside what is being read; the rest waits its turn. */
    bn_uia.notify(&provider_of(NULL)->simple, NotificationKind_Other, at_once ? NotificationProcessing_ImportantAll : NotificationProcessing_All, s, of);
    SysFreeString(s);
    SysFreeString(of);
    free(t);
}

void bn_access_go_on_from(BnView *v) {
    reads_from = v->id;
    if (bn_uia.answer && bn_uia.listening()) tell_focus();
}

LRESULT bn_access_object(HWND window, WPARAM w, LPARAM l) {
    if ((LONG)l != ROOT_OBJECT || !load()) return 0;
    /* From now on somebody may listen. */
    pending = TRUE;
    return bn_uia.answer(window, w, l, &provider_of(NULL)->simple);
}

void bn_access_focus(void) {
    reads_from = 0;
    if (!bn_uia.answer || !bn_uia.listening()) return;
    in_focus = 0;
    link_focus = 0;
    tell_focus();
}

void bn_access_gone(BnView *v) {
    while (v->n_links) retire(v->links[--v->n_links]);
    free(v->links);
    v->links = NULL;
    if (v->provider) retire(v->provider);
    v->provider = NULL;
}

void bn_access_stop(void) {
    if (bn_uia.answer) bn_uia.answer(bn_host.window, 0, 0, NULL);
    pending = primed = FALSE;
    reads_from = 0;
}
