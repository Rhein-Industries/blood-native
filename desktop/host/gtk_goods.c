// Ported in part from nsh crates/nsh-platform-linux/src/{file_drop,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What another program hands over, by dropping or by the clipboard, in the form of BN_EV_DROP: files, pictures, links
 * and texts. A picture that is in no file is put into a folder of the host's own, which is gone when the window
 * closes. And what is dragged out of the window. */
#include "gtk_host.h"
#include <glib/gstdio.h>
#include <string.h>

/* More than this is taken from no program. */
enum { MOST_BYTES = 256 << 20, LONGEST_LINK = 2 * 16384 + 64 };

/* A link as browsers built on Firefox's code or Chromium pass it on: UTF-16, the address and then a line
 * with its title. Chromium offers a link as nothing else. */
#define LINK_MIME "text/x-moz-url"

/* ---- the list ---- */

/* A part of what there is. The signs that keep the parts from each other are left out of what others wrote. */
static void add_part(GString *l, char kind, const char *s) {
    if (l->len) g_string_append_c(l, '\x1e');
    g_string_append_c(l, kind);
    for (; *s; s++) if (*s != '\x1e' && *s != '\x1f') g_string_append_c(l, *s);
}

/* `size` is below 0 if nobody knows it. */
static void add_file(GString *l, const char *name, const char *path, const char *kind, double size, const char *more) {
    char bytes[32] = "";
    if (size >= 0) g_snprintf(bytes, sizeof bytes, "%.0f", size);
    g_string_append_printf(l, "%sf%s\x1f%s\x1f%s\x1f%s\x1f\x1f%s", l->len ? "\x1e" : "", name, path, kind, bytes, more);
}

/* ---- copying ---- */

/* Says how it is written, as browsers do: LibreOffice and others take it for Latin letters otherwise. */
#define HTML_START "<meta http-equiv=\"content-type\" content=\"text/html; charset=utf-8\">"

void bn_copy(GdkClipboard *to, const char *text, const char *html) {
    if (!html || !*html) { gdk_clipboard_set_text(to, text); return; }
    char *page = g_strconcat(HTML_START, html, NULL);
    GBytes *bytes = g_bytes_new_take(page, strlen(page));
    /* The best form first, for programs that take the first they know. */
    GdkContentProvider *all = gdk_content_provider_new_union((GdkContentProvider *[]){gdk_content_provider_new_for_bytes("text/html", bytes), gdk_content_provider_new_typed(G_TYPE_STRING, text)}, 2);
    gdk_clipboard_set_content(to, all);
    g_object_unref(all);
    g_bytes_unref(bytes);
}

/* ---- files of our own ---- */

static char *own_folder;
static int made;

/* A new path for a file of this name, in a folder to itself, so that it can keep its name. */
static char *new_path(const char *name) {
    if (!own_folder) own_folder = g_dir_make_tmp("blood-XXXXXX", NULL);
    if (!own_folder) return NULL;
    char number[16];
    g_snprintf(number, sizeof number, "%d", ++made);
    char *folder = g_build_filename(own_folder, number, NULL), *path = g_mkdir(folder, 0700) == 0 ? g_build_filename(folder, name, NULL) : NULL;
    g_free(folder);
    return path;
}

static void remove_all(const char *folder) {
    GDir *d = g_dir_open(folder, 0, NULL);
    const char *name;
    while (d && (name = g_dir_read_name(d))) {
        char *path = g_build_filename(folder, name, NULL);
        if (g_file_test(path, G_FILE_TEST_IS_DIR) && !g_file_test(path, G_FILE_TEST_IS_SYMLINK)) remove_all(path); else g_unlink(path);
        g_free(path);
    }
    if (d) g_dir_close(d);
    g_rmdir(folder);
}

/* ---- reading it, one after the other ---- */

typedef struct {
    GObject *from; /* a GdkClipboard or a GdkDrop */
    GdkContentFormats *has;
    double most;
    GString *files, *rest;
    GString *closed;   /* files that this program may not read, while there may be a picture in their place */
    gboolean any_link, pictured;
    const char *kind;  /* of the picture that is read */
    BnGoodsDone done;
    gpointer data;
    GCancellable *cancel;
} Reading;

static void read_link(Reading *r);
static void read_picture(Reading *r);
static void read_html(Reading *r);
static void read_text(Reading *r);
static void finish(Reading *r);

static gboolean can_be(Reading *r, GType type) {
    GdkContentFormats *all = gdk_content_formats_union_deserialize_gtypes(gdk_content_formats_ref(r->has));
    gboolean can = gdk_content_formats_contain_gtype(all, type);
    gdk_content_formats_unref(all);
    return can;
}
static gboolean has(Reading *r, const char *mime) { return gdk_content_formats_contain_mime_type(r->has, mime); }
static gboolean has_text(Reading *r) { return has(r, "text/plain") || has(r, "text/plain;charset=utf-8") || has(r, "UTF8_STRING") || gdk_content_formats_contain_gtype(r->has, G_TYPE_STRING); }

static void read_value(Reading *r, GType type, GAsyncReadyCallback next) {
    if (GDK_IS_DROP(r->from)) gdk_drop_read_value_async(GDK_DROP(r->from), type, G_PRIORITY_DEFAULT, r->cancel, next, r);
    else gdk_clipboard_read_value_async(GDK_CLIPBOARD(r->from), type, G_PRIORITY_DEFAULT, r->cancel, next, r);
}
static const GValue *value_of(Reading *r, GAsyncResult *result) {
    return GDK_IS_DROP(r->from) ? gdk_drop_read_value_finish(GDK_DROP(r->from), result, NULL) : gdk_clipboard_read_value_finish(GDK_CLIPBOARD(r->from), result, NULL);
}

typedef struct { Reading *r; void (*next)(Reading *r, GBytes *bytes); } Bytes;

static void on_bytes(GObject *to, GAsyncResult *result, gpointer data) {
    Bytes *b = data;
    gssize n = g_output_stream_splice_finish(G_OUTPUT_STREAM(to), result, NULL);
    GBytes *bytes = n >= 0 && n <= MOST_BYTES ? g_memory_output_stream_steal_as_bytes(G_MEMORY_OUTPUT_STREAM(to)) : NULL;
    b->next(b->r, bytes);
    if (bytes) g_bytes_unref(bytes);
    g_free(b);
}

static void on_stream(GObject *from, GAsyncResult *result, gpointer data) {
    Bytes *b = data;
    GInputStream *s = GDK_IS_DROP(from) ? gdk_drop_read_finish(GDK_DROP(from), result, NULL, NULL) : gdk_clipboard_read_finish(GDK_CLIPBOARD(from), result, NULL, NULL);
    if (!s) { b->next(b->r, NULL); g_free(b); return; }
    GOutputStream *to = g_memory_output_stream_new_resizable();
    g_output_stream_splice_async(to, s, G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET, G_PRIORITY_DEFAULT, b->r->cancel, on_bytes, b);
    g_object_unref(to);
    g_object_unref(s);
}

static void read_bytes(Reading *r, const char *mime, void (*next)(Reading *r, GBytes *bytes)) {
    Bytes *b = g_new0(Bytes, 1);
    *b = (Bytes){r, next};
    if (GDK_IS_DROP(r->from)) gdk_drop_read_async(GDK_DROP(r->from), (const char *[]){mime, NULL}, G_PRIORITY_DEFAULT, r->cancel, on_stream, b);
    else gdk_clipboard_read_async(GDK_CLIPBOARD(r->from), (const char *[]){mime, NULL}, G_PRIORITY_DEFAULT, r->cancel, on_stream, b);
}

/* Files of this computer have their paths, and every other address is a link. A file manager says it like this
 * for both, and so does a browser for a link. A file whose name is no text keeps its address too, as a path that
 * was put into letters would lead nowhere. */
static void add_address(Reading *r, GFile *f) {
    gboolean web = g_file_has_uri_scheme(f, "http") || g_file_has_uri_scheme(f, "https");
    char *path = web ? NULL : g_file_get_path(f), *uri = NULL;
    if (path && g_utf8_validate(path, -1, NULL) && !strpbrk(path, "\x1e\x1f")) {
        GStatBuf s;
        gboolean there = g_stat(path, &s) == 0, plain = there && S_ISREG(s.st_mode), large = plain && r->most > 0 && (double)s.st_size > r->most;
        char *name = g_path_get_basename(path), *type = g_content_type_guess(name, NULL, 0, NULL), *kind = there && S_ISDIR(s.st_mode) ? g_strdup("inode/directory") : g_content_type_get_mime_type(type);
        /* A program in a sandbox copies a picture as a file of its own, and as what is in it. */
        gboolean stays = !r->closed || (there && !plain) || g_access(path, R_OK) == 0;
        add_file(stays ? r->files : r->closed, name, large ? "" : path, kind && strcmp(kind, "application/octet-stream") ? kind : "", plain ? (double)s.st_size : -1, large ? "b" : "");
        g_free(kind);
        g_free(type);
        g_free(name);
    } else if ((uri = g_file_get_uri(f))) {
        add_part(r->rest, BN_GOODS_LINK, uri);
        r->any_link = TRUE;
    }
    g_free(path);
    g_free(uri);
}

static void on_files(GObject *from, GAsyncResult *result, gpointer data) {
    (void)from;
    Reading *r = data;
    const GValue *value = value_of(r, result);
    GSList *files = value && G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST) ? gdk_file_list_get_files(g_value_get_boxed(value)) : NULL;
    for (GSList *f = files; f; f = f->next) add_address(r, f->data);
    g_slist_free(files);
    read_link(r);
}

/* The letters of UTF-16, up to a zero or, for a `line`, to its end. NULL if they are none, or if a line that is not
 * `whole` does not end. */
static char *from_utf16(const guint8 *p, gsize n, gboolean line, gboolean whole) {
    gboolean big = n > 1 && p[0] == 0xfe && p[1] == 0xff, ends = whole;
    if (big || (n > 1 && p[0] == 0xff && p[1] == 0xfe)) { p += 2; n -= 2; }
    gunichar2 *all = g_new(gunichar2, n / 2 + 1);
    glong len = 0;
    for (gsize i = 0; i + 1 < n; i += 2) {
        gunichar2 c = big ? (gunichar2)(p[i] << 8 | p[i + 1]) : (gunichar2)(p[i + 1] << 8 | p[i]);
        if (!c || (line && (c == '\n' || c == '\r'))) { ends = TRUE; break; }
        all[len++] = c;
    }
    char *text = ends && len ? g_utf16_to_utf8(all, len, NULL, NULL, NULL) : NULL;
    g_free(all);
    return text;
}

static void on_link(Reading *r, GBytes *bytes) {
    gsize n = 0;
    const guint8 *p = bytes ? g_bytes_get_data(bytes, &n) : NULL;
    char *url = p ? from_utf16(p, MIN(n, LONGEST_LINK), TRUE, n < LONGEST_LINK) : NULL;
    if (url && g_ascii_strncasecmp(url, "file:", 5) == 0) { GFile *f = g_file_new_for_uri(url); add_address(r, f); g_object_unref(f); }
    else if (url) { add_part(r->rest, BN_GOODS_LINK, url); r->any_link = TRUE; }
    g_free(url);
    read_picture(r);
}

static void read_link(Reading *r) {
    if (!r->files->len && !r->any_link && has(r, LINK_MIME)) read_bytes(r, LINK_MIME, on_link);
    else read_picture(r);
}

/* Formats that hold a picture as a file does, the best first. */
static const struct { const char *kind, *file; } pictures[] = {{"image/png", "picture.png"}, {"image/jpeg", "picture.jpg"}, {"image/gif", "picture.gif"}, {"image/webp", "picture.webp"}, {"image/svg+xml", "picture.svg"}};

static void add_picture(Reading *r, const char *name, const char *kind, GBytes *bytes) {
    gsize n = 0;
    const void *p = bytes ? g_bytes_get_data(bytes, &n) : NULL;
    if (!n) return;
    r->pictured = TRUE;
    if (r->most > 0 && (double)n > r->most) { add_file(r->files, name, "", kind, (double)n, "b"); return; }
    char *path = new_path(name);
    if (path && g_file_set_contents(path, p, (gssize)n, NULL)) add_file(r->files, name, path, kind, (double)n, "t");
    g_free(path);
}

/* Without a picture the files are named that could not be read. */
static void end_picture(Reading *r) {
    if (r->closed && r->closed->len && !r->pictured) {
        if (r->files->len) g_string_append_c(r->files, '\x1e');
        g_string_append(r->files, r->closed->str);
    }
    read_html(r);
}

static void on_picture(Reading *r, GBytes *bytes) {
    for (size_t i = 0; i < G_N_ELEMENTS(pictures); i++) if (!strcmp(pictures[i].kind, r->kind)) add_picture(r, pictures[i].file, r->kind, bytes);
    end_picture(r);
}

static void on_texture(GObject *from, GAsyncResult *result, gpointer data) {
    (void)from;
    Reading *r = data;
    const GValue *value = value_of(r, result);
    GdkTexture *t = value && G_VALUE_HOLDS(value, GDK_TYPE_TEXTURE) ? g_value_get_object(value) : NULL;
    GBytes *png = t ? gdk_texture_save_to_png_bytes(t) : NULL;
    add_picture(r, "picture.png", "image/png", png);
    if (png) g_bytes_unref(png);
    end_picture(r);
}

/* With files there it is only the picture of one of them, unless they cannot be read. */
static void read_picture(Reading *r) {
    r->kind = NULL;
    for (size_t i = G_N_ELEMENTS(pictures); i-- > 0;) if (has(r, pictures[i].kind)) r->kind = pictures[i].kind;
    if (r->files->len && !(r->closed && r->closed->len)) end_picture(r);
    else if (r->kind) read_bytes(r, r->kind, on_picture);
    else if (can_be(r, GDK_TYPE_TEXTURE)) read_value(r, GDK_TYPE_TEXTURE, on_texture);
    else end_picture(r);
}

/* UTF-8, or UTF-16 with a mark, as Firefox writes it. */
static void on_html(Reading *r, GBytes *bytes) {
    gsize n = 0;
    const guint8 *p = bytes ? g_bytes_get_data(bytes, &n) : NULL;
    /* Some end it with a zero. */
    while (n && !p[n - 1] && !(n > 1 && p[0] >= 0xfe)) n--;
    if (n > 3 && !memcmp(p, "\xef\xbb\xbf", 3)) { p += 3; n -= 3; }
    char *html = !n ? NULL : n > 1 && ((p[0] == 0xff && p[1] == 0xfe) || (p[0] == 0xfe && p[1] == 0xff)) ? from_utf16(p, n, FALSE, TRUE) : g_utf8_make_valid((const char *)p, (gssize)n);
    if (html && *html) add_part(r->rest, BN_GOODS_HTML, html);
    g_free(html);
    read_text(r);
}

static void read_html(Reading *r) { if (has(r, "text/html")) read_bytes(r, "text/html", on_html); else read_text(r); }

static void on_text(GObject *from, GAsyncResult *result, gpointer data) {
    (void)from;
    Reading *r = data;
    const GValue *value = value_of(r, result);
    const char *text = value && G_VALUE_HOLDS_STRING(value) ? g_value_get_string(value) : NULL;
    /* A file manager says once more where its files are. */
    gboolean names = text && r->files->len && (*text == '/' || g_ascii_strncasecmp(text, "file:", 5) == 0);
    if (text && *text && !names) {
        char *valid = g_utf8_make_valid(text, -1);
        add_part(r->rest, BN_GOODS_TEXT, valid);
        g_free(valid);
    }
    finish(r);
}

static void read_text(Reading *r) {
    /* The address of a link is there as a text as well. */
    if (has_text(r) && !r->any_link && can_be(r, G_TYPE_STRING)) read_value(r, G_TYPE_STRING, on_text); else finish(r);
}

static GPtrArray *readings; /* those under way */

static void finish(Reading *r) {
    if (r->rest->len) g_string_append_printf(r->files, "%s%s", r->files->len ? "\x1e" : "", r->rest->str);
    if (!g_cancellable_is_cancelled(r->cancel)) r->done(r->files->str, r->data);
    if (readings) g_ptr_array_remove_fast(readings, r);
    g_free(r->data);
    g_string_free(r->files, TRUE);
    g_string_free(r->rest, TRUE);
    if (r->closed) g_string_free(r->closed, TRUE);
    gdk_content_formats_unref(r->has);
    g_object_unref(r->cancel);
    g_object_unref(r->from);
    g_free(r);
}

static Reading *new_reading(GObject *from, GdkContentFormats *has, double most, BnGoodsDone done, gpointer data) {
    Reading *r = g_new0(Reading, 1);
    *r = (Reading){.from = g_object_ref(from), .has = gdk_content_formats_ref(has), .most = most, .files = g_string_new(NULL), .rest = g_string_new(NULL), .done = done, .data = data, .cancel = g_cancellable_new()};
    if (!readings) readings = g_ptr_array_new();
    g_ptr_array_add(readings, r);
    return r;
}

void bn_read_goods(GObject *from, double most, BnGoodsDone done, gpointer data) {
    Reading *r = new_reading(from, GDK_IS_DROP(from) ? gdk_drop_get_formats(GDK_DROP(from)) : gdk_clipboard_get_formats(GDK_CLIPBOARD(from)), most, done, data);
    if (can_be(r, GDK_TYPE_TEXTURE)) r->closed = g_string_new(NULL);
    if (can_be(r, GDK_TYPE_FILE_LIST)) read_value(r, GDK_TYPE_FILE_LIST, on_files); else read_link(r);
}

char *bn_text_in(const char *goods) {
    for (const char *p = goods; *p;) {
        size_t n = strcspn(p, "\x1e");
        if (*p == BN_GOODS_TEXT) return g_strndup(p + 1, n - 1);
        p += n + (p[n] != 0);
    }
    return NULL;
}

/* ---- what is dragged over the window ---- */

static struct { uint64_t id; guint64 born; } over; /* the view that hears of it */
static GdkDrop *drop;       /* the drag that is over the window */
static char *offered;       /* what is known of it */
static gboolean taken;      /* it may be let go where it is */
static double last_x, last_y;

static BnView *over_view(void) {
    BnView *v = over.id ? bn_find(over.id) : NULL;
    return v && v->born == over.born ? v : NULL;
}

static void set_over(BnView *v) {
    BnView *old = over_view();
    if (v == old) return;
    if (old) bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = old->id});
    over.id = v ? v->id : 0;
    over.born = v ? v->born : 0;
    taken = TRUE;
    if (v) bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = v->id, .a = 1});
}

static graphene_point_t in_view(BnView *v, double x, double y) {
    graphene_point_t p = GRAPHENE_POINT_INIT((float)x, (float)y), at;
    return gtk_widget_compute_point(GTK_WIDGET(bn_stage), GTK_WIDGET(v), &p, &at) ? at : p;
}

static void offer(void) {
    BnView *v = over_view();
    if (!v) return;
    graphene_point_t p = in_view(v, last_x, last_y);
    bn_push((BnEvent){.kind = BN_EV_OFFER, .id = v->id, .a = (double)p.x, .b = (double)p.y, .text = offered ? offered : ""});
}

/* The view that takes what is dragged. A text that is no file goes into a field by itself, which GTK sees to. */
static BnView *taker(double x, double y) {
    GtkWidget *hit = gtk_widget_pick(GTK_WIDGET(bn_stage), x, y, GTK_PICK_DEFAULT);
    BnView *v = bn_owner(hit);
    GdkContentFormats *has = drop ? gdk_drop_get_formats(drop) : NULL;
    gboolean plain = has && (gdk_content_formats_contain_mime_type(has, "text/plain;charset=utf-8") || gdk_content_formats_contain_mime_type(has, "text/plain") || gdk_content_formats_contain_gtype(has, G_TYPE_STRING));
    gboolean files = has && (gdk_content_formats_contain_mime_type(has, "text/uri-list") || gdk_content_formats_contain_gtype(has, GDK_TYPE_FILE_LIST));
    if (v && v->edit && plain && !files && bn_field_writes(v)) return NULL;
    while (v && !(v->wants & BN_WANTS_DROP)) v = v->parent_id ? bn_find(v->parent_id) : NULL;
    return v;
}

/* A desktop may have chosen to move what is dragged before anybody could answer. Nothing is taken away
 * from where it was if there is a choice. */
static GdkDragAction action(void) {
    if (!over_view() || !taken) return 0;
    return !drop || gdk_drop_get_actions(drop) & GDK_ACTION_COPY ? GDK_ACTION_COPY : GDK_ACTION_MOVE;
}

void bn_take_drop(gboolean yes) {
    if (taken == yes || !over_view()) return;
    taken = yes;
    /* The program that is dragged from shows it, also while nothing moves. */
    if (drop) gdk_drop_status(drop, GDK_ACTION_COPY | GDK_ACTION_MOVE, action());
}

/* Its files and links are known soon after it came. The rest is not read before it is let go. */
static void on_known(const char *goods, gpointer data) {
    if (!drop || *(GdkDrop **)data != drop || !strchr("fl", *goods) || !*goods) return;
    g_free(offered);
    offered = g_strdup(goods);
    offer();
}

static void look_at(GdkDrop *d) {
    GString *all = g_string_new(NULL);
    GdkContentFormats *has = gdk_drop_get_formats(d);
    gsize n = 0;
    const char *const *kinds = gdk_content_formats_get_mime_types(has, &n);
    for (gsize i = 0; i < n; i++) if (strchr(kinds[i], '/')) add_part(all, BN_GOODS_KIND, kinds[i]);
    if (!n && gdk_content_formats_contain_gtype(has, GDK_TYPE_FILE_LIST)) add_part(all, BN_GOODS_KIND, "text/uri-list");
    if (!n && gdk_content_formats_contain_gtype(has, G_TYPE_STRING)) add_part(all, BN_GOODS_KIND, "text/plain");
    g_free(offered);
    offered = g_string_free(all, FALSE);
    if (!gdk_content_formats_contain_mime_type(has, "text/uri-list") && !gdk_content_formats_contain_gtype(has, GDK_TYPE_FILE_LIST)) return;
    bn_read_files(G_OBJECT(d), on_known, g_memdup2(&d, sizeof d));
}

/* The files and addresses alone. */
static void on_only_files(GObject *from, GAsyncResult *result, gpointer data) {
    (void)from;
    Reading *r = data;
    const GValue *value = value_of(r, result);
    GSList *files = value && G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST) ? gdk_file_list_get_files(g_value_get_boxed(value)) : NULL;
    for (GSList *f = files; f; f = f->next) add_address(r, f->data);
    g_slist_free(files);
    finish(r);
}

void bn_read_files(GObject *from, BnGoodsDone done, gpointer data) {
    Reading *r = new_reading(from, gdk_drop_get_formats(GDK_DROP(from)), 0, done, data);
    read_value(r, GDK_TYPE_FILE_LIST, on_only_files);
}

static GdkDragAction drag_to(GdkDrop *d, double x, double y) {
    gboolean news = d != drop;
    if (news) { drop = d; look_at(d); }
    BnView *was = over_view(), *v = taker(x, y);
    gboolean moved = news || v != was || x != last_x || y != last_y;
    last_x = x;
    last_y = y;
    set_over(v);
    if (moved) offer();
    return action();
}

static GdkDragAction on_drag(GtkDropTargetAsync *t, GdkDrop *d, double x, double y, gpointer data) { (void)t, (void)data; return drag_to(d, x, y); }

static void leaves(void) {
    set_over(NULL);
    drop = NULL;
    g_clear_pointer(&offered, g_free);
}
static void on_leave(GtkDropTargetAsync *t, GdkDrop *d, gpointer data) { (void)t, (void)data; if (d == drop) leaves(); }

typedef struct { GdkDrop *drop; uint64_t id; guint64 born; double x, y; GdkDragAction action; } Dropped;

static void on_dropped(const char *goods, gpointer data) {
    Dropped *d = data;
    BnView *v = bn_find(d->id);
    gboolean any = v && v->born == d->born && *goods;
    if (any) {
        graphene_point_t p = in_view(v, d->x, d->y);
        bn_push((BnEvent){.kind = BN_EV_DROP, .id = v->id, .a = (double)p.x, .b = (double)p.y, .text = goods});
    } else if (v && v->born == d->born) {
        /* It could not be read, or held nothing. */
        bn_push((BnEvent){.kind = BN_EV_DRAG_OVER, .id = v->id});
    }
    gdk_drop_finish(d->drop, any ? d->action : 0);
}

static gboolean on_drop(GtkDropTargetAsync *t, GdkDrop *d, double x, double y, gpointer data) {
    (void)t, (void)data;
    GdkDragAction a = drag_to(d, x, y);
    BnView *v = over_view();
    if (!v) { leaves(); return FALSE; }
    if (!a) { leaves(); gdk_drop_finish(d, 0); return TRUE; }
    /* A drop says itself that nothing is over it any more. */
    Dropped one = {d, v->id, v->born, x, y, a};
    over.id = 0;
    leaves();
    bn_read_goods(G_OBJECT(d), v->typing.paste_most, on_dropped, g_memdup2(&one, sizeof one));
    return TRUE;
}

void bn_goods_open(void) {
    /* Without formats it hears of everything. */
    GtkDropTargetAsync *t = gtk_drop_target_async_new(NULL, GDK_ACTION_COPY | GDK_ACTION_MOVE);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(t), GTK_PHASE_CAPTURE);
    g_signal_connect(t, "drag-enter", G_CALLBACK(on_drag), NULL);
    g_signal_connect(t, "drag-motion", G_CALLBACK(on_drag), NULL);
    g_signal_connect(t, "drag-leave", G_CALLBACK(on_leave), NULL);
    g_signal_connect(t, "drop", G_CALLBACK(on_drop), NULL);
    gtk_widget_add_controller(GTK_WIDGET(bn_stage), GTK_EVENT_CONTROLLER(t));
}

void bn_goods_close(void) {
    for (guint i = 0; readings && i < readings->len; i++) g_cancellable_cancel(((Reading *)readings->pdata[i])->cancel);
    over.id = 0;
    leaves();
    if (own_folder) remove_all(own_folder);
    g_clear_pointer(&own_folder, g_free);
    made = 0;
}

/* ---- a view that is dragged out ---- */

static GdkContentProvider *on_carry(GtkDragSource *s, double x, double y, gpointer data) {
    BnView *v = data;
    if (!v->carried || v->wants & BN_DISABLED || bn_is_shielded(v)) return NULL;
    /* Its picture as it looks now, held where the pointer took it. */
    GdkPaintable *live = gtk_widget_paintable_new(GTK_WIDGET(v)), *still = gdk_paintable_get_current_image(live);
    gtk_drag_source_set_icon(s, still, (int)x, (int)y);
    g_object_unref(still);
    g_object_unref(live);
    return g_object_ref(v->carried);
}
/* The desktop has the pointer from here on, and nobody else hears where it goes. */
static void on_carry_begin(GtkDragSource *s, GdkDrag *d, gpointer data) { (void)s, (void)d, (void)data; bn_pointers_lost(); }
/* Also when nothing took it, after on_carry_failed. */
static void on_carried(GtkDragSource *s, GdkDrag *d, gboolean gone, gpointer data) {
    (void)d, (void)gone;
    gboolean failed = g_object_steal_data(G_OBJECT(s), "bn-failed") != NULL;
    bn_push((BnEvent){.kind = BN_EV_CARRIED, .id = ((BnView *)data)->id, .a = !failed});
}
static gboolean on_carry_failed(GtkDragSource *s, GdkDrag *d, GdkDragCancelReason why, gpointer data) {
    (void)d, (void)why, (void)data;
    g_object_set_data(G_OBJECT(s), "bn-failed", s);
    return FALSE;
}

GtkEventController *bn_make_carrier(BnView *v) {
    GtkDragSource *s = gtk_drag_source_new();
    gtk_drag_source_set_actions(s, GDK_ACTION_COPY);
    g_signal_connect(s, "prepare", G_CALLBACK(on_carry), v);
    g_signal_connect(s, "drag-begin", G_CALLBACK(on_carry_begin), v);
    g_signal_connect(s, "drag-end", G_CALLBACK(on_carried), v);
    g_signal_connect(s, "drag-cancel", G_CALLBACK(on_carry_failed), v);
    return GTK_EVENT_CONTROLLER(s);
}
