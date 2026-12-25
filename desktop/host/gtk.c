/* GTK 4 host: the window, the event queue, what the app can know of its surroundings, and the
 * changes to the tree of views. See native_host.h for the interface, gtk_view.c for what a view is
 * and gtk_input.c for the pointer, the keys and the focus. */
#include "gtk_host.h"
#include <math.h>

GtkWidget *bn_window;
BnView *bn_stage;
int bn_applying;
guint bn_changes;

static GHashTable *views;   /* id -> BnView */
static GQueue events = G_QUEUE_INIT;
static GByteArray *current; /* the event bn_next returned */
static gint woken;
static gint64 started;
static guint64 births, known; /* views made so far, and before the update at hand */
static gboolean shown, frame_asked;
static int opens;           /* the app said that the window shows with its first content, or below 0 that it does not */
static guint fonts;         /* how often the system's fonts changed */
static gboolean fonts_added, language_set; /* by the update at hand */
static int stage_w, stage_h;

/* Deeper trees than this are refused: GTK draws and measures them by recursion. */
enum { MOST_DEEP = 1000 };

BnView *bn_find(uint64_t id) { return views ? g_hash_table_lookup(views, &id) : NULL; }

BnView *bn_owner(GtkWidget *w) {
    for (; w; w = gtk_widget_get_parent(w)) {
        if (BN_IS_VIEW(w) && !BN_VIEW(w)->is_holder && BN_VIEW(w) != bn_stage) return BN_VIEW(w);
    }
    return NULL;
}

gboolean bn_is_new(BnView *v) { return bn_applying && v->born > known; }

double bn_now(void) {
    if (!started) started = g_get_monotonic_time();
    return (double)(g_get_monotonic_time() - started) / 1000;
}

/* ---- the queue ---- */

typedef struct { BnEvent ev; char *text; double time; guint64 born; } Queued;

/* Only the last of these matters while the app has not looked yet. */
static gboolean replaces(const BnEvent *a, const BnEvent *b) {
    if (a->kind != b->kind || a->id != b->id) return FALSE;
    if (a->kind == BN_EV_POINTER) return a->code == b->code && a->d == b->d && (a->code & 0xff) != 0 && (a->code & 0xff) != 2 && (a->code & 0xff) != 3;
    if (a->kind == BN_EV_SCROLLING) return a->code == b->code && a->code == BN_SCROLL_DRAG;
    if (a->kind == BN_EV_PINCH) return a->code == b->code && a->code == BN_PINCH_MOVE;
    return a->kind == BN_EV_SCROLL || a->kind == BN_EV_OFFER || a->kind == BN_EV_CARET || a->kind == BN_EV_ZOOMED || a->kind == BN_EV_ENV || a->kind == BN_EV_FRAME || a->kind == BN_EV_TEXT || a->kind == BN_EV_NUMBER || a->kind == BN_EV_SELECT;
}

/* What only the user can bring about. GTK reports the app's own changes the same way. */
static gboolean is_users(uint8_t kind) {
    return kind == BN_EV_TEXT || kind == BN_EV_SELECT || kind == BN_EV_NUMBER || kind == BN_EV_TOGGLE || kind == BN_EV_PRESS || kind == BN_EV_SUBMIT;
}

void bn_push(BnEvent ev) {
    if (!bn_window || (bn_applying && is_users(ev.kind))) return;
    Queued *last = g_queue_peek_tail(&events), *q;
    if (last && replaces(&last->ev, &ev)) {
        q = last;
        g_free(q->text);
    } else {
        q = g_new0(Queued, 1);
        g_queue_push_tail(&events, q);
    }
    BnView *v = ev.id ? bn_find(ev.id) : NULL;
    q->ev = ev;
    q->ev.text = NULL;
    q->text = g_strdup(ev.text);
    q->time = bn_now();
    q->born = v ? v->born : 0;
}

gboolean bn_is_waiting(BnView *v, uint8_t kind) {
    for (GList *l = events.head; l; l = l->next) {
        Queued *q = l->data;
        if (q->ev.kind == kind && q->born == v->born) return TRUE;
    }
    return FALSE;
}

static void put(const void *p, guint n) { g_byte_array_append(current, p, n); }

/* Moves the next event to `current`. One from a view that is gone is passed over, also if there is
 * another view with its id by now. */
static gboolean take(void) {
    Queued *q;
    if (!current) current = g_byte_array_new();
    g_byte_array_set_size(current, 0);
    while ((q = g_queue_pop_head(&events))) {
        BnView *v = q->born ? bn_find(q->ev.id) : NULL;
        gboolean valid = !q->born || (v && v->born == q->born);
        if (valid) {
            bn_session_taken(&q->ev);
            uint32_t len = q->text ? (uint32_t)strlen(q->text) : 0;
            put(&q->ev.kind, 1); put(&q->ev.id, 8); put(&q->time, 8);
            put(&q->ev.a, 8); put(&q->ev.b, 8); put(&q->ev.c, 8); put(&q->ev.d, 8);
            put(&q->ev.mods, 4); put(&q->ev.code, 4); put(&len, 4);
            if (len) put(q->text, len);
        }
        g_free(q->text);
        g_free(q);
        if (valid) return TRUE;
    }
    return FALSE;
}

static void set_flag(gpointer flag) { *(gboolean *)flag = TRUE; }

/* How many frames were begun. */
static gint64 frames(void) {
    GdkFrameClock *clock = bn_stage ? gtk_widget_get_frame_clock(GTK_WIDGET(bn_stage)) : NULL;
    return clock ? gdk_frame_clock_get_frame_counter(clock) : 0;
}

size_t bn_next(double ms) {
    gboolean late = FALSE, got;
    if (isnan(ms)) ms = 0;
    bn_session_waits();
    gint64 before = frames();
    guint timer = ms > 0 ? g_timeout_add_once((guint)ceil(MIN(ms, 1e9)), set_flag, &late) : 0;
    while (!(got = take()) && !late && !bn_turning() && !g_atomic_int_compare_and_exchange(&woken, 1, 0)) {
        /* While something moves and a frame takes longer than it may, the next one is always due already. An
         * app that does not wait goes on after one. */
        if (!g_main_context_iteration(NULL, ms != 0) && ms == 0) break;
        if (ms == 0 && frames() != before) break;
    }
    if (timer && !late) g_source_remove(timer);
    return got ? current->len : 0;
}

void bn_read(uint8_t *out, size_t cap) {
    size_t n = current ? MIN(cap, current->len) : 0;
    if (n) memcpy(out, current->data, n);
}

void bn_wake(void) {
    g_atomic_int_set(&woken, 1);
    g_main_context_wakeup(NULL);
}

static gboolean on_frame(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
    (void)w, (void)clock, (void)data;
    frame_asked = FALSE;
    bn_push((BnEvent){.kind = BN_EV_FRAME});
    return G_SOURCE_REMOVE;
}

void bn_want_frame(void) {
    if (!bn_stage || frame_asked) return;
    frame_asked = TRUE;
    gtk_widget_add_tick_callback(GTK_WIDGET(bn_stage), on_frame, NULL, NULL);
}

/* ---- surroundings ---- */

/* The first language that the user reads. */
static void push_locale(void) {
    char *tag = bn_languages();
    tag[strcspn(tag, ",")] = 0;
    bn_push((BnEvent){.kind = BN_EV_LOCALE, .text = tag});
    g_free(tag);
}

gboolean bn_moves(void) {
    gboolean moves = TRUE;
    g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &moves, NULL);
    return moves && !bn_system_less_motion();
}

/* What goes on by itself stops when the user wants less of it, and begins again. */
static void follow_motion(void) {
    static int was = -1;
    if (was == bn_moves()) return;
    was = bn_moves();
    GHashTableIter i;
    gpointer v;
    g_hash_table_iter_init(&i, views);
    while (g_hash_table_iter_next(&i, NULL, &v)) bn_view_replay(v);
}

void bn_push_env(void) {
    if (!bn_window) return;
    follow_motion();
    uint32_t flags = BN_ENV_CORE_KEYS;
    /* What the desktop has, also where the app has GTK draw the other. */
    if (bn_system_dark()) flags |= BN_ENV_DARK;
    if (!bn_moves()) flags |= BN_ENV_LESS_MOTION;
    if (bn_system_contrast()) flags |= BN_ENV_CONTRAST;
    if (bn_system_rtl()) flags |= BN_ENV_RTL;
    if (gtk_window_is_active(GTK_WINDOW(bn_window))) flags |= BN_ENV_ACTIVE;
    flags |= bn_window_state();
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(bn_window));
    bn_push((BnEvent){.kind = BN_EV_ENV, .a = stage_w, .b = stage_h, .c = surface ? gdk_surface_get_scale(surface) : 1, .d = fonts, .mods = flags});
}

void bn_root_resized(int w, int h) {
    if (w == stage_w && h == stage_h) return;
    stage_w = w;
    stage_h = h;
    bn_push_env();
    /* GTK is about to place what is inside and to paint. An app that waits answers right now, so that this
     * frame already shows what it makes of the new size. */
    if (shown) bn_turn();
}

static void on_surroundings(GObject *o, GParamSpec *p, gpointer data) {
    (void)o, (void)p, (void)data;
    bn_life_changed();
    bn_push_env();
}
static void on_active(GObject *o, GParamSpec *p, gpointer data) {
    (void)p, (void)data;
    if (gtk_window_is_active(GTK_WINDOW(o))) bn_session_active();
    bn_push_env();
}

gboolean bn_is_shown(void) { return shown; }

/* Puts the window away while the app runs on, or brings it to the front. */
static void show_window(gboolean on) {
    if (on) gtk_window_present(GTK_WINDOW(bn_window));
    else gtk_widget_set_visible(bn_window, FALSE);
    bn_life_changed();
}

void bn_reopen(void) { bn_push((BnEvent){.kind = BN_EV_REOPEN}); }
void bn_ask_to_quit(void) { bn_push((BnEvent){.kind = BN_EV_CLOSE, .code = BN_CLOSE_QUIT}); }

/* `anew` if there are other files. */
static void fonts_changed(gboolean anew) {
    if (!views) return;
    fonts++;
    fonts_added = language_set = FALSE;
    if (anew) bn_load_fonts();
    bn_tell_text_scale();
    bn_pango_reset();
    GHashTableIter i;
    gpointer v;
    bn_applying++;
    g_hash_table_iter_init(&i, views);
    while (g_hash_table_iter_next(&i, NULL, &v)) bn_view_refont(v);
    bn_applying--;
    bn_push_env();
}

static void on_fonts(GObject *o, GParamSpec *p, gpointer data) { (void)o, (void)data; fonts_changed(strcmp(p->name, "gtk-fontconfig-timestamp") == 0); }

static const char *const window_states[] = {"notify::maximized", "notify::fullscreened", "notify::visible"};
static const char *const font_settings[] = {"notify::gtk-font-name", "notify::gtk-xft-dpi", "notify::gtk-xft-antialias", "notify::gtk-xft-hinting", "notify::gtk-xft-hintstyle", "notify::gtk-xft-rgba", "notify::gtk-hint-font-metrics", "notify::gtk-font-rendering", "notify::gtk-fontconfig-timestamp"};

/* ---- window ---- */

static gboolean on_close(GtkWindow *w, gpointer data) {
    (void)w, (void)data;
    bn_push((BnEvent){.kind = BN_EV_CLOSE});
    return TRUE; /* the app closes the window with bn_close */
}

/* The desktop finds an app's icon, and screen readers its name, by the name of the program. */
static void name_program(const char *title) {
    if (bn_app_id()) g_set_prgname(bn_app_id());
    char *path = g_get_prgname() ? NULL : g_file_read_link("/proc/self/exe", NULL), *name = path ? g_path_get_basename(path) : NULL;
    if (name) g_set_prgname(name);
    g_free(name);
    g_free(path);
    if (!g_get_application_name() || g_strcmp0(g_get_application_name(), g_get_prgname()) == 0) g_set_application_name(title);
}

uint32_t bn_open(const uint8_t *title, size_t title_len, double width, double height) {
    if (bn_window) return 0;
    char *t = bn_dup((BnStr){(const char *)title, (uint32_t)title_len});
    name_program(t);
    /* All of that has to be in place before GTK starts, which it does once. */
    if (!gtk_is_initialized()) bn_before_start();
    if (!gtk_init_check()) { g_free(t); return 0; }
    bn_now();
    views = g_hash_table_new(g_int64_hash, g_int64_equal);
    bn_window = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(bn_window), t);
    g_free(t);
    stage_w = (int)CLAMP(width, 1, 30000);
    stage_h = (int)CLAMP(height, 1, 30000);
    shown = frame_asked = FALSE;
    opens = 0;
    bn_stage = bn_view_make(0, BN_KIND_VIEW, 0);
    gtk_window_set_child(GTK_WINDOW(bn_window), GTK_WIDGET(bn_stage));
    g_signal_connect(bn_window, "close-request", G_CALLBACK(on_close), NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(window_states); i++) g_signal_connect(bn_window, window_states[i], G_CALLBACK(on_surroundings), NULL);
    g_signal_connect(bn_window, "notify::is-active", G_CALLBACK(on_active), NULL);
    GtkSettings *s = gtk_widget_get_settings(bn_window);
    g_signal_connect(s, "notify::gtk-enable-animations", G_CALLBACK(on_surroundings), NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(font_settings); i++) if (g_object_class_find_property(G_OBJECT_GET_CLASS(s), font_settings[i] + strlen("notify::"))) g_signal_connect(s, font_settings[i], G_CALLBACK(on_fonts), NULL);
    bn_window_options(BN_WINDOW_FRAMED | BN_WINDOW_RESIZABLE, 0, 0);
    bn_input_open();
    bn_goods_open();
    /* The window has its surface, and so its scale, but shows only with the first content. */
    gtk_widget_realize(bn_window);
    bn_set_size(stage_w, stage_h);
    g_signal_connect(gtk_native_get_surface(GTK_NATIVE(bn_window)), "notify::scale", G_CALLBACK(on_surroundings), NULL);
    g_signal_connect(gtk_native_get_surface(GTK_NATIVE(bn_window)), "notify::state", G_CALLBACK(on_surroundings), NULL);
    bn_facts_open();
    bn_session_signals();
    push_locale();
    bn_watch_texts();
    bn_push_env();
    return 1;
}

void bn_close(void) {
    if (!bn_window) return;
    GtkSettings *s = gtk_widget_get_settings(bn_window);
    g_signal_handlers_disconnect_by_func(s, on_surroundings, NULL);
    g_signal_handlers_disconnect_by_func(s, on_fonts, NULL);
    g_signal_handlers_disconnect_by_func(bn_window, on_surroundings, NULL);
    bn_forget_texts();
    g_signal_handlers_disconnect_by_func(bn_window, on_active, NULL);
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(bn_window));
    if (surface) g_signal_handlers_disconnect_by_func(surface, on_surroundings, NULL);
    bn_facts_close();
    bn_goods_close();
    bn_input_close();
    bn_keep_end();
    GtkWidget *w = bn_window;
    /* Nothing that happens from here on is an event. */
    bn_window = NULL;
    bn_stage = NULL;
    /* A file dialog or a link that was just asked for wants to know the name of the window's surface first, and
     * GTK reaches for that surface when the name comes, also if it is gone. So the answers come before it goes. */
    gtk_widget_set_visible(w, FALSE);
    gdk_display_sync(gtk_widget_get_display(w));
    for (int i = 0; i < 1000 && g_main_context_iteration(NULL, FALSE); i++) {}
    gtk_window_destroy(GTK_WINDOW(w));
    while (g_main_context_iteration(NULL, FALSE)) {}
    g_clear_pointer(&views, g_hash_table_destroy);
    while (take()) {}
}

/* ---- changes ---- */

/* What an update says about a new view comes right behind it. The view goes into its place only after that, as
 * GTK sends screen readers a message for every single thing that is said about one in the window. */
static BnView *fresh, *fresh_after;

static void place_fresh(void) {
    if (!fresh) return;
    BnView *v = fresh;
    GtkWidget *into = v->awaits;
    fresh = NULL;
    v->awaits = NULL;
    gtk_widget_insert_after(GTK_WIDGET(v), into, fresh_after ? GTK_WIDGET(fresh_after) : NULL);
    bn_view_count(v);
    bn_view_aim(v);
}

static void create(BnIn *in) {
    uint64_t id = bn_u64(in), parent = bn_u64(in), after = bn_u64(in);
    uint8_t kind = bn_u8(in);
    uint32_t layer = bn_u32(in);
    uint8_t role = bn_u8(in);
    BnView *p = parent ? bn_find(parent) : bn_stage, *s = after ? bn_find(after) : NULL;
    if (in->bad || !id || kind > BN_KIND_NATIVE || !p || p->depth >= MOST_DEEP || bn_find(id)) return;
    GtkWidget *holder = GTK_WIDGET(bn_holder(p));
    if (after && (!s || gtk_widget_get_parent(GTK_WIDGET(s)) != holder)) return;
    /* A field or a control is GTK's and takes no others inside. */
    if (p->kind != BN_KIND_VIEW && p->kind != BN_KIND_SCROLL) return;
    BnView *v = bn_view_make(id, kind, role);
    v->born = ++births;
    v->parent_id = parent;
    v->layer = layer;
    v->depth = p->depth + 1;
    g_hash_table_insert(views, &v->id, v);
    bn_changes++;
    v->awaits = holder;
    fresh = v;
    fresh_after = s;
}

static void forget(GtkWidget *w) {
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) forget(c);
    if (!BN_IS_VIEW(w)) return;
    bn_view_end_element(BN_VIEW(w));
    if (!BN_VIEW(w)->id) return;
    /* GTK keeps one that is being dragged until that is over. */
    bn_view_goes(BN_VIEW(w));
    g_hash_table_remove(views, &BN_VIEW(w)->id);
}

static void remove_view(BnView *v) {
    if (!v) return;
    /* GTK would look for another widget to focus, which is the core's to decide. */
    bn_drop_focus(GTK_WIDGET(v));
    forget(GTK_WIDGET(v));
    bn_view_uncount(v);
    bn_changes++;
    gtk_widget_unparent(GTK_WIDGET(v));
}

static void move_view(BnView *v, uint64_t after) {
    BnView *s = after ? bn_find(after) : NULL;
    if (!v || s == v || (after && (!s || gtk_widget_get_parent(GTK_WIDGET(s)) != gtk_widget_get_parent(GTK_WIDGET(v))))) return;
    bn_changes++;
    /* First means behind GTK's own part of the view, if it has one. */
    gtk_widget_insert_after(GTK_WIDGET(v), gtk_widget_get_parent(GTK_WIDGET(v)), s ? GTK_WIDGET(s) : NULL);
}

static void set_extent(BnView *v, float w, float h) {
    if (!v || !v->holder) return;
    v->holder->extent_w = w - v->look.border.left;
    v->holder->extent_h = h - v->look.border.top;
    gtk_widget_queue_resize(GTK_WIDGET(v->holder));
    bn_view_hold(v->holder);
}

/* ---- commands ---- */

static void on_launched(GObject *o, GAsyncResult *r, gpointer data) {
    (void)data;
    GError *e = NULL;
    if (!gtk_uri_launcher_launch_finish(GTK_URI_LAUNCHER(o), r, &e)) g_message("cannot open %s: %s", gtk_uri_launcher_get_uri(GTK_URI_LAUNCHER(o)), e->message);
    g_clear_error(&e);
}

static void open_url(BnStr url) {
    char *u = bn_dup(url);
    /* A path is meant as the file there. */
    char *file = g_path_is_absolute(u) ? g_filename_to_uri(u, NULL, NULL) : NULL;
    GtkUriLauncher *l = gtk_uri_launcher_new(file ? file : u);
    gtk_uri_launcher_launch(l, GTK_WINDOW(bn_window), NULL, on_launched, NULL);
    g_object_unref(l);
    g_free(file);
    g_free(u);
}

typedef struct { uint64_t id; guint64 born; } Asked;
static gpointer asked(BnView *v) { Asked a = {v->id, v->born}; return g_memdup2(&a, sizeof a); }
/* The view that asked, unless another has its number by now. */
static BnView *who_asked(Asked *a) { BnView *v = bn_find(a->id); return v && v->born == a->born ? v : NULL; }

static void on_pasted(GObject *clipboard, GAsyncResult *result, gpointer data) {
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(clipboard), result, NULL);
    BnView *v = who_asked(data);
    g_free(data);
    if (v) bn_push((BnEvent){.kind = BN_EV_PASTE, .id = v->id, .text = text ? text : ""});
    g_free(text);
}

static void paste_text(BnView *v, GdkClipboard *from) { gdk_clipboard_read_text_async(from, NULL, on_pasted, asked(v)); }

static void on_goods(const char *goods, gpointer data) {
    BnView *v = who_asked(data);
    if (!v) return;
    bn_push((BnEvent){.kind = BN_EV_PASTED, .id = v->id, .text = goods});
    char *text = v->typing.tells & BN_HOLDS_PASTE ? NULL : bn_text_in(goods);
    if (!(v->typing.tells & BN_HOLDS_PASTE)) bn_push((BnEvent){.kind = BN_EV_PASTE, .id = v->id, .text = text ? text : ""});
    g_free(text);
}

/* Also of what the app draws itself it may want to hear all that was pasted. */
static void paste(BnView *v) {
    GdkClipboard *from = gtk_widget_get_clipboard(bn_window);
    if (v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE)) bn_read_goods(G_OBJECT(from), v->typing.paste_most, on_goods, asked(v));
    else paste_text(v, from);
}

/* Files and a text as other programs take them. `files` has the last first. */
static GdkContentProvider *carried(GSList *files, const char *text) {
    GdkContentProvider *all[2];
    gsize n = 0;
    if (files) {
        GSList *in_order = NULL;
        for (GSList *f = files; f; f = f->next) in_order = g_slist_prepend(in_order, f->data);
        GdkFileList *list = gdk_file_list_new_from_list(in_order);
        all[n++] = gdk_content_provider_new_typed(GDK_TYPE_FILE_LIST, list);
        g_boxed_free(GDK_TYPE_FILE_LIST, list);
        g_slist_free(in_order);
    }
    if (*text) all[n++] = gdk_content_provider_new_typed(G_TYPE_STRING, text);
    return n ? gdk_content_provider_new_union(all, n) : NULL;
}

/* A desktop may have the middle button paste nothing, which fields of GTK's follow by themselves. */
static void paste_selected(BnView *v) {
    gboolean on = TRUE;
    g_object_get(gtk_widget_get_settings(bn_window), "gtk-enable-primary-paste", &on, NULL);
    if (on) paste_text(v, gtk_widget_get_primary_clipboard(bn_window));
    else bn_push((BnEvent){.kind = BN_EV_PASTE, .id = v->id, .text = ""});
}

/* What a user could have done as well comes when all changes are there, so that it is an event like any other. */
static GPtrArray *later; /* of GBytes: the code, then the operation */

static void do_later(uint8_t op, BnIn *in) {
    size_t n = (size_t)(in->end - in->p);
    uint8_t *copy = g_malloc(n + 1);
    copy[0] = op;
    memcpy(copy + 1, in->p, n);
    if (!later) later = g_ptr_array_new_with_free_func((GDestroyNotify)g_bytes_unref);
    g_ptr_array_add(later, g_bytes_new_take(copy, n + 1));
}

/* The text on the page that is selected, for a copy that no field is asked for. */
static void copy_selected(void) {
    GHashTableIter i;
    gpointer v;
    int from, to;
    g_hash_table_iter_init(&i, views);
    while (g_hash_table_iter_next(&i, NULL, &v)) {
        GtkWidget *l = BN_VIEW(v)->inner;
        if (GTK_IS_LABEL(l) && gtk_label_get_selection_bounds(GTK_LABEL(l), &from, &to)) { gtk_widget_activate_action(l, "clipboard.copy", NULL); return; }
    }
}

static void do_as_user(uint8_t op, BnIn *in) {
    if (op == BN_OP_PASS_KEY) { uint8_t on = bn_u8(in); if (!in->bad) bn_pass_key(on != 0); return; }
    uint8_t what = op == BN_OP_EDIT ? bn_u8(in) : 0;
    uint64_t id = bn_u64(in);
    BnView *v = bn_find(id);
    if (in->bad) return;
    if (op == BN_OP_EDIT && v) bn_field_edit(v, what);
    if (op == BN_OP_EDIT && !id && what == BN_EDIT_COPY) copy_selected();
    if (op == BN_OP_END_COMPOSING && v) { if (v->edit) bn_field_end_composing(v); else bn_end_composing(v); }
    if (op != BN_OP_INSERT || !v) return;
    char *text = bn_dup(bn_str(in));
    if (in->bad) {}
    else if (v->edit) bn_field_insert(v, text);
    else if (v->wants & BN_WANTS_TEXT) { bn_end_composing(v); bn_push((BnEvent){.kind = BN_EV_KEY_TEXT, .id = id, .text = text}); }
    g_free(text);
}

static void apply(BnIn *in, uint8_t op) {
    BnView *v = NULL;
    /* Every operation up to the choice of a text names its node first. */
    if ((op != BN_OP_CREATE && op != BN_OP_BLUR && op <= BN_OP_SELECT) || op == BN_OP_PASTE || op == BN_OP_TYPE_AT || op == BN_OP_PASTE_SELECTED || op == BN_OP_ZOOM_TO || op == BN_OP_TELL || op == BN_OP_FOCUS_INTO || op == BN_OP_SNAPSHOT) v = bn_find(bn_u64(in));
    if (!v || v != fresh || op < BN_OP_FRAME || op > BN_OP_ATTRS) place_fresh();
    switch (op) {
    case BN_OP_CREATE: create(in); break;
    case BN_OP_REMOVE: remove_view(v); break;
    case BN_OP_MOVE: { uint64_t after = bn_u64(in); if (!in->bad) move_view(v, after); break; }
    case BN_OP_FRAME: {
        BnRect r;
        BnSides s;
        r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
        s.top = bn_f32(in); s.right = bn_f32(in); s.bottom = bn_f32(in); s.left = bn_f32(in);
        BnStick k = bn_stick(in);
        if (v && !in->bad) bn_view_set_frame(v, r, s, k);
        break;
    }
    case BN_OP_LOOK: {
        BnLook l = bn_look(in);
        if (v && !in->bad) bn_view_set_look(v, l); else bn_look_free(&l);
        break;
    }
    case BN_OP_CONTENT: {
        uint32_t n = bn_u32(in);
        const uint8_t *p = n ? bn_take(in, n) : in->p;
        if (v && !in->bad) bn_view_set_content(v, p, n);
        break;
    }
    case BN_OP_WANTS: { uint32_t w = bn_u32(in); if (v && !in->bad) bn_view_wants(v, w); break; }
    case BN_OP_ACCESS: { BnAccess a = bn_access(in); if (v && !in->bad) bn_view_set_access(v, a); break; }
    case BN_OP_EXTENT: { float w = bn_f32(in), h = bn_f32(in); if (!in->bad) set_extent(v, w, h); break; }
    case BN_OP_TOUCH: { BnTouch t = bn_touch(in); if (v && !in->bad) bn_view_touch(v, t); break; }
    case BN_OP_TYPING: {
        BnTyping t = bn_typing(in);
        if (!v || in->bad) break;
        gboolean carets = t.tells & ~v->typing.tells & BN_TELLS_CARET;
        v->typing = t;
        bn_field_restyle(v);
        if (carets) bn_field_caret_anew(v);
        break;
    }
    case BN_OP_MENU: if (v) bn_view_set_items(v, in); break;
    case BN_OP_CARRY: {
        uint16_t n = bn_u16(in);
        GSList *files = NULL;
        while (n-- && !in->bad) { char *path = bn_dup(bn_str(in)); files = g_slist_prepend(files, g_file_new_for_path(path)); g_free(path); }
        char *text = bn_dup(bn_str(in));
        if (v && !in->bad) bn_view_carry(v, carried(files, text));
        g_slist_free_full(files, g_object_unref);
        g_free(text);
        break;
    }
    case BN_OP_ATTRS: if (v) bn_element_attrs(v->element, in); break;
    case BN_OP_TELL: if (v) bn_element_command(v->element, in); break;
    case BN_OP_FOCUS_INTO: if (v) bn_focus_element(v, bn_u8(in) ? BN_FOCUS_BACK : BN_FOCUS_FORWARD); break;
    case BN_OP_FOCUS: if (v) bn_command_focus(v); break;
    case BN_OP_BLUR: gtk_window_set_focus(GTK_WINDOW(bn_window), NULL); break;
    case BN_OP_REVEAL: if (v) bn_reveal(v); break;
    case BN_OP_SCROLL_TO: { float x = bn_f32(in), y = bn_f32(in); uint8_t smooth = bn_u8(in); if (in->bad || !v) break; if (v->edit) bn_field_scroll_to(v, (double)y); else bn_scroll_to(v, (double)x, (double)y, smooth ? 250 : 0); break; }
    case BN_OP_ZOOM_TO: { float zoom = bn_f32(in), x = bn_f32(in), y = bn_f32(in); uint8_t smooth = bn_u8(in); if (v && !in->bad) bn_zoom_to(v, zoom, (double)x, (double)y, smooth != 0); break; }
    case BN_OP_SELECT: { uint64_t a = bn_u64(in), b = bn_u64(in); if (v && !in->bad) bn_field_select(v, a, b); break; }
    case BN_OP_TITLE: { char *t = bn_dup(bn_str(in)); if (!in->bad) gtk_window_set_title(GTK_WINDOW(bn_window), t); g_free(t); break; }
    case BN_OP_COPY: {
        char *t = bn_dup(bn_str(in)), *html = in->p < in->end ? bn_dup(bn_str(in)) : NULL;
        if (!in->bad) bn_copy(gtk_widget_get_clipboard(bn_window), t, html);
        g_free(t);
        g_free(html);
        break;
    }
    case BN_OP_OPEN_URL: { BnStr u = bn_str(in); if (!in->bad) open_url(u); break; }
    case BN_OP_RESIZE: { float w = bn_f32(in), h = bn_f32(in); if (!in->bad) bn_set_size((double)w, (double)h); break; }
    case BN_OP_MINIMIZE: gtk_window_minimize(GTK_WINDOW(bn_window)); break;
    case BN_OP_MAXIMIZE: bn_maximize(); break;
    case BN_OP_RESTORE: bn_restore(); break;
    case BN_OP_FULLSCREEN: { uint8_t on = bn_u8(in); if (in->bad) break; if (on) gtk_window_fullscreen(GTK_WINDOW(bn_window)); else gtk_window_unfullscreen(GTK_WINDOW(bn_window)); break; }
    case BN_OP_SHOW: { uint8_t on = bn_u8(in); if (in->bad) break; if (shown) show_window(on != 0); else opens = on ? 1 : -1; break; }
    case BN_OP_ANSWER: { uint8_t what = bn_u8(in); if (!in->bad) bn_session_answer(what); break; }
    case BN_OP_APPEARANCE: { uint8_t look = bn_u8(in); if (!in->bad) bn_force_look(look); break; }
    case BN_OP_ANNOUNCE: { uint8_t at_once = bn_u8(in); char *t = bn_dup(bn_str(in)); if (!in->bad) bn_announce(t, at_once != 0); g_free(t); break; }
    case BN_OP_READER_FOCUS: { BnView *to = bn_find(bn_u64(in)); if (to && !in->bad) bn_reader_focus(to); break; }
    case BN_OP_PASTE: if (v) paste(v); break;
    case BN_OP_FINGER: { uint32_t finger = bn_u32(in); uint64_t to = bn_u64(in); if (!in->bad) bn_finger_given(finger, to); break; }
    case BN_OP_TAKE_DROP: { uint8_t yes = bn_u8(in); if (!in->bad) bn_take_drop(yes != 0); break; }
    case BN_OP_TAKE_KEYS: bn_take_keys(in); break;
    case BN_OP_TYPE_INTO: { uint64_t to = bn_u64(in); if (!in->bad) bn_type_into(to); break; }
    case BN_OP_INSERT: case BN_OP_END_COMPOSING: case BN_OP_EDIT: case BN_OP_PASS_KEY: do_later(op, in); break;
    case BN_OP_COPY_SELECTED: { char *t = bn_dup(bn_str(in)); if (!in->bad) gdk_clipboard_set_text(gtk_widget_get_primary_clipboard(bn_window), t); g_free(t); break; }
    case BN_OP_PASTE_SELECTED: if (v) paste_selected(v); break;
    case BN_OP_TYPE_AT: {
        BnRect r;
        r.x = bn_f32(in); r.y = bn_f32(in); r.w = bn_f32(in); r.h = bn_f32(in);
        if (v && !in->bad) bn_type_at(v, r);
        break;
    }
    case BN_OP_WINDOW: { uint8_t flags = bn_u8(in); float w = bn_f32(in), h = bn_f32(in); if (in->bad) break; bn_window_options(flags, w, h); bn_push_env(); break; }
    case BN_OP_FONT: { char *path = bn_dup(bn_str(in)); if (!in->bad && bn_add_font(path)) fonts_added = TRUE; g_free(path); break; }
    case BN_OP_KEEP_FONT: { BnFont f = bn_kept_font(in); if (!in->bad && bn_keep_font(f)) fonts_added = TRUE; break; }
    case BN_OP_KEEP_PICTURE: { BnStr name = bn_str(in); BnPicture p = bn_picture(in); if (!in->bad) bn_keep_picture(name, p); break; }
    case BN_OP_DROP_PICTURE: { BnStr name = bn_str(in); if (!in->bad) bn_drop_picture(name); break; }
    case BN_OP_SNAPSHOT: { float scale = bn_f32(in); if (v && !in->bad) bn_snapshot(v, scale); break; }
    case BN_OP_LANGUAGE: { uint8_t rtl = bn_u8(in); char *tag = bn_dup(bn_str(in)); if (!in->bad && bn_set_language(tag, rtl)) language_set = TRUE; g_free(tag); break; }
    default: break; /* from a later version of the core */
    }
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    BnIn in = {bytes, bytes + len, 0};
    if (!bn_window) return 0;
    uint32_t version = bn_u32(&in);
    known = births;
    gboolean whole = FALSE;
    if (version != BN_WIRE_VERSION) in.bad = 1;
    bn_changes = 0;
    bn_applying++;
    while (!in.bad) {
        BnIn part;
        uint8_t op = bn_next_op(&in, &part);
        if (op == BN_OP_END) { whole = !in.bad; break; }
        apply(&part, op);
        in.bad |= part.bad;
    }
    place_fresh();
    if (fonts_added || language_set) fonts_changed(fonts_added);
    bn_update_reach();
    bn_link_views();
    bn_watch_elements();
    if (whole) bn_read_out(known);
    if (whole && !shown) {
        shown = TRUE;
        if (opens ? opens > 0 : !bn_starts_hidden()) gtk_window_present(GTK_WINDOW(bn_window));
        bn_life_changed();
    }
    bn_applying--;
    bn_focus_moved();
    GPtrArray *now = g_steal_pointer(&later);
    for (guint i = 0; now && i < now->len; i++) {
        gsize n;
        const uint8_t *p = g_bytes_get_data(now->pdata[i], &n);
        BnIn one = {p + 1, p + n, 0};
        do_as_user(*p, &one);
        in.bad |= one.bad;
    }
    if (now) g_ptr_array_unref(now);
    if (in.bad) whole = FALSE;
    if (!whole) g_warning("changes that cannot be read, after %zu of %zu bytes", (size_t)(in.p - bytes), len);
    return whole;
}

/* ---- tests ---- */

uint32_t bn_probe(uint32_t what, uint64_t id, double a, double b, const uint8_t *text, size_t len) {
    if (!bn_window) return 0;
    BnView *v = bn_find(id);
    char *t = bn_dup((BnStr){(const char *)text, (uint32_t)len});
    uint32_t done = 1;
    if (what == BN_EV_KEY) {
        bn_key(t, (uint32_t)a);
    } else if (!v || !gtk_widget_is_sensitive(GTK_WIDGET(v)) || !bn_is_reached(v)) {
        done = 0;
    } else if (what == BN_EV_PRESS && v->kind == BN_KIND_CONTROL) {
        if (GTK_IS_BUTTON(v->inner)) g_signal_emit_by_name(v->inner, "clicked");
        else done = v->inner && gtk_widget_activate(v->inner);
    } else if (what == BN_EV_PRESS) {
        done = (uint32_t)bn_press(v);
    } else if (what == BN_EV_LINK) {
        done = (uint32_t)bn_press_link(v, t);
    } else if (what == BN_EV_TEXT && v->edit && GTK_IS_EDITABLE(v->edit)) {
        int at = gtk_editable_get_position(GTK_EDITABLE(v->edit));
        gtk_editable_insert_text(GTK_EDITABLE(v->edit), t, -1, &at);
        gtk_editable_set_position(GTK_EDITABLE(v->edit), at);
    } else if (what == BN_EV_TEXT && v->edit) {
        gtk_text_buffer_insert_at_cursor(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit)), t, -1);
    } else if ((what == BN_EV_KEY_TEXT || what == BN_EV_COMPOSE || what == BN_EV_PASTE) && v->wants & BN_WANTS_TEXT) {
        bn_push((BnEvent){.kind = (uint8_t)what, .id = id, .a = a, .b = b, .text = t});
    } else if ((what == BN_EV_DROP_TEXT || what == BN_EV_DROP) && v->wants & BN_WANTS_DROP) {
        bn_push((BnEvent){.kind = (uint8_t)what, .id = id, .a = a, .b = b, .text = t});
    } else if (what == BN_PROBE_COMPOSE && v->edit) {
        g_signal_emit_by_name(v->edit, "preedit-changed", t);
    } else if (what == BN_EV_NUMBER && v->inner && GTK_IS_RANGE(v->inner)) {
        gtk_range_set_value(GTK_RANGE(v->inner), a);
    } else if (what == BN_EV_FOCUS) {
        done = (uint32_t)bn_grab(v, FALSE);
    } else if (what == BN_EV_SCROLL && v->holder) {
        bn_scroll_to(v, a, b, 0);
    } else if (what == BN_EV_HOVER) {
        bn_set_hovered(v, a != 0);
    } else {
        done = 0;
    }
    g_free(t);
    return done;
}

static GtkAdjustment *down(BnView *v) { return gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(v->inner)); }

/* One line for each view: depth, id, kind, its place in the window as GTK has it, and its text. */
static void dump(GtkWidget *w, int depth, GString *out) {
    if (BN_IS_VIEW(w) && BN_VIEW(w)->id) {
        BnView *v = BN_VIEW(w);
        graphene_rect_t r = GRAPHENE_RECT_INIT(0, 0, 0, 0);
        if (!gtk_widget_compute_bounds(w, GTK_WIDGET(bn_stage), &r)) r = GRAPHENE_RECT_INIT(0, 0, 0, 0);
        g_string_append_printf(out, "%d %" G_GUINT64_FORMAT " %u %g %g %g %g", depth, v->id, v->kind, r.origin.x, r.origin.y, r.size.width, r.size.height);
        if (v->layout) g_string_append_printf(out, " %s", pango_layout_get_text(v->layout));
        if (v->edit && GTK_IS_EDITABLE(v->edit)) g_string_append_printf(out, " %s|%d", gtk_editable_get_text(GTK_EDITABLE(v->edit)), gtk_editable_get_position(GTK_EDITABLE(v->edit)));
        if (v->edit && GTK_IS_TEXT_VIEW(v->edit)) {
            GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->edit));
            GtkTextIter from, to;
            gtk_text_buffer_get_bounds(b, &from, &to);
            char *t = gtk_text_buffer_get_text(b, &from, &to, TRUE);
            int at;
            g_object_get(b, "cursor-position", &at, NULL);
            g_string_append_printf(out, " %s|%d", t, at);
            g_free(t);
        }
        if (v->inner && GTK_IS_BUTTON(v->inner)) g_string_append_printf(out, " %s", gtk_button_get_label(GTK_BUTTON(v->inner)));
        if (v->inner && GTK_IS_CHECK_BUTTON(v->inner)) g_string_append_printf(out, " %s|%d", gtk_check_button_get_label(GTK_CHECK_BUTTON(v->inner)), gtk_check_button_get_active(GTK_CHECK_BUTTON(v->inner)));
        if (v->inner && GTK_IS_SWITCH(v->inner)) g_string_append_printf(out, " %d", gtk_switch_get_active(GTK_SWITCH(v->inner)));
        if (v->inner && GTK_IS_RANGE(v->inner)) g_string_append_printf(out, " %.2f", gtk_range_get_value(GTK_RANGE(v->inner)));
        if (v->holder) g_string_append_printf(out, " scrolled %g of %g, page %g", bn_scroll_at(v, FALSE), gtk_adjustment_get_upper(down(v)), gtk_adjustment_get_page_size(down(v)));
        GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(bn_window));
        if (f && bn_owner(f) == v) g_string_append(out, " [focus]");
        g_string_append_c(out, '\n');
        depth++;
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) dump(c, depth, out);
}

size_t bn_probe_dump(uint8_t *out, size_t cap) {
    GString *s = g_string_new(NULL);
    if (bn_stage) dump(GTK_WIDGET(bn_stage), 0, s);
    size_t len = s->len, n = MIN(len, cap);
    if (n) memcpy(out, s->str, n);
    g_string_free(s, TRUE);
    return len;
}
