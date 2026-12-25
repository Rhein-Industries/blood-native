/* The clipboard of the GTK host: text along with its HTML, and all that is pasted into a node that asks for it. */
#include "gtk_host.h"
#include <glib/gstdio.h>

/* ---- copying ---- */

/* Says how it is written, as browsers do: LibreOffice and others take it for Latin letters otherwise. */
#define HTML_START "<meta http-equiv=\"content-type\" content=\"text/html; charset=utf-8\">"

void bn_copy(GdkClipboard *to, const char *text, const char *html) {
    if (!html || !*html) {
        gdk_clipboard_set_text(to, text);
        return;
    }
    char *page = g_strconcat(HTML_START, html, NULL);
    GBytes *bytes = g_bytes_new_take(page, strlen(page));
    /* The best form first, for programs that take the first they know. */
    GdkContentProvider *both[] = {gdk_content_provider_new_for_bytes("text/html", bytes), gdk_content_provider_new_typed(G_TYPE_STRING, text)};
    GdkContentProvider *all = gdk_content_provider_new_union(both, 2);
    gdk_clipboard_set_content(to, all);
    g_object_unref(all);
    g_bytes_unref(bytes);
}

/* ---- pasting ---- */

/* What is there is asked for one form after the other, and all of it comes as one event. */
enum { READ_HTML, READ_TEXT, READ_FILES, READ_PICTURE, READ_ALL };
typedef struct {
    uint64_t id;
    guint64 born;
    double most;       /* bytes of a picture, 0 for any number */
    int step;
    gboolean shown;    /* there were files or a text, and a picture beside them is only what they look like */
    const char *kind;  /* of the picture that is being read */
    GString *parts;    /* as BN_GOODS_* says */
    char *text;        /* what is typed in after all was told, or NULL where the app does that */
} Paste;

static const char *const HTML[] = {"text/html", NULL};
static const struct { const char *kind, *ending; } PICTURES[] = {
    {"image/png", "png"}, {"image/jpeg", "jpg"}, {"image/gif", "gif"}, {"image/webp", "webp"}, {"image/svg+xml", "svg"}, {"image/bmp", "bmp"}, {"image/tiff", "tiff"},
};

/* The text without what stands between parts, which nobody means to paste. */
static char *plain(const char *text, gssize len) {
    char *t = g_utf8_make_valid(text, len);
    for (char *c = t; *c; c++) if (*c == 0x1e || *c == 0x1f) *c = ' ';
    return t;
}

static void add_part(Paste *p, char what, const char *text) {
    if (p->parts->len) g_string_append_c(p->parts, 0x1e);
    g_string_append_c(p->parts, what);
    g_string_append(p->parts, text);
}

static void add_file(Paste *p, const char *name, const char *path, const char *kind, double size, const char *url, const char *flags) {
    char bytes[G_ASCII_DTOSTR_BUF_SIZE] = "";
    if (size >= 0) g_ascii_dtostr(bytes, sizeof bytes, size);
    char *own = plain(name, -1);
    char *text = g_strjoin("\x1f", own, path, kind, bytes, url, flags, NULL);
    add_part(p, BN_GOODS_FILE, text);
    g_free(text);
    g_free(own);
}

/* A file that is pasted, or a link: file managers and browsers say both as an address. */
static void add_pasted(Paste *p, GFile *f) {
    char *uri = g_file_get_uri(f), *path = g_file_get_path(f), *name = g_file_get_basename(f);
    if (g_file_has_uri_scheme(f, "http") || g_file_has_uri_scheme(f, "https")) {
        add_part(p, BN_GOODS_LINK, uri);
    } else {
        gboolean good = path && g_utf8_validate(path, -1, NULL) && !strchr(path, 0x1f) && !strchr(path, 0x1e);
        GFileInfo *i = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE, G_FILE_QUERY_INFO_NONE, NULL, NULL);
        const char *type = i ? g_file_info_get_content_type(i) : NULL;
        char *kind = type ? g_content_type_get_mime_type(type) : NULL;
        add_file(p, name ? name : "", good ? path : "", kind ? kind : "", i ? (double)g_file_info_get_size(i) : -1, good ? "" : uri, "");
        g_free(kind);
        g_clear_object(&i);
        p->shown = TRUE;
    }
    g_free(uri);
    g_free(path);
    g_free(name);
}

/* The clipboard has the bytes of a picture and no file, so it gets one that the app may take. */
static void add_picture(Paste *p, const void *bytes, gsize len) {
    const char *ending = "png";
    for (guint i = 0; i < G_N_ELEMENTS(PICTURES); i++) if (!strcmp(PICTURES[i].kind, p->kind)) ending = PICTURES[i].ending;
    char *name = g_strconcat("image.", ending, NULL), *pattern = g_strconcat("pasted-XXXXXX.", ending, NULL), *path = NULL;
    GError *e = NULL;
    int file = -1;
    if (p->most > 0 && (double)len > p->most) {
        add_file(p, name, "", p->kind, (double)len, "", "b");
    } else if ((file = g_file_open_tmp(pattern, &path, &e)) >= 0 && g_close(file, &e) && g_file_set_contents(path, bytes, (gssize)len, &e)) {
        add_file(p, name, path, p->kind, (double)len, "", "t");
    } else {
        g_message("cannot keep a pasted picture: %s", e->message);
        g_error_free(e);
    }
    g_free(path);
    g_free(pattern);
    g_free(name);
}

static void read_next(GdkClipboard *from, Paste *p);

/* HTML may come in UTF-16 with a mark at its start, or with a zero at its end. */
static char *html_text(const char *bytes, gsize len) {
    const guint8 *b = (const guint8 *)bytes;
    char *wide = NULL;
    if (len >= 2 && ((b[0] == 0xff && b[1] == 0xfe) || (b[0] == 0xfe && b[1] == 0xff))) {
        gsize n = 0;
        wide = g_convert(bytes, (gssize)(len - len % 2), "UTF-8", "UTF-16", NULL, &n, NULL);
        bytes = wide ? wide : "", len = wide ? n : 0;
    }
    while (len > 0 && !bytes[len - 1]) len--;
    char *text = plain(bytes, (gssize)len);
    g_free(wide);
    return text;
}

typedef struct { GdkClipboard *from; Paste *p; } Reading;

static void on_bytes(GObject *memory, GAsyncResult *result, gpointer data) {
    Reading *r = data;
    GMemoryOutputStream *m = G_MEMORY_OUTPUT_STREAM(memory);
    if (g_output_stream_splice_finish(G_OUTPUT_STREAM(memory), result, NULL) >= 0) {
        const char *bytes = g_memory_output_stream_get_data(m);
        gsize len = g_memory_output_stream_get_data_size(m);
        if (len && r->p->step == READ_PICTURE) {
            add_picture(r->p, bytes, len);
        } else if (len) {
            char *html = html_text(bytes, len);
            if (*html) add_part(r->p, BN_GOODS_HTML, html);
            g_free(html);
        }
    }
    r->p->step++;
    read_next(r->from, r->p);
    g_object_unref(r->from);
    g_free(r);
}

static void on_stream(GObject *from, GAsyncResult *result, gpointer data) {
    Paste *p = data;
    const char *kind = NULL;
    GInputStream *in = gdk_clipboard_read_finish(GDK_CLIPBOARD(from), result, &kind, NULL);
    if (!in) {
        p->step++;
        read_next(GDK_CLIPBOARD(from), p);
        return;
    }
    p->kind = kind; /* an interned text */
    Reading *r = g_new(Reading, 1);
    *r = (Reading){g_object_ref(GDK_CLIPBOARD(from)), p};
    GOutputStream *memory = g_memory_output_stream_new_resizable();
    g_output_stream_splice_async(memory, in, G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET, G_PRIORITY_DEFAULT, NULL, on_bytes, r);
    g_object_unref(memory);
    g_object_unref(in);
}

static void on_text(GObject *from, GAsyncResult *result, gpointer data) {
    Paste *p = data;
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(from), result, NULL);
    if (text && *text) {
        char *own = plain(text, -1);
        add_part(p, BN_GOODS_TEXT, own);
        p->shown = TRUE;
        if (p->text) g_free(p->text), p->text = g_strdup(own);
        g_free(own);
    }
    g_free(text);
    p->step++;
    read_next(GDK_CLIPBOARD(from), p);
}

static void on_files(GObject *from, GAsyncResult *result, gpointer data) {
    Paste *p = data;
    const GValue *v = gdk_clipboard_read_value_finish(GDK_CLIPBOARD(from), result, NULL);
    if (v && G_VALUE_HOLDS(v, GDK_TYPE_FILE_LIST)) {
        GSList *files = gdk_file_list_get_files(g_value_get_boxed(v));
        for (GSList *f = files; f; f = f->next) add_pasted(p, f->data);
        g_slist_free(files);
    }
    p->step++;
    read_next(GDK_CLIPBOARD(from), p);
}

static void read_next(GdkClipboard *from, Paste *p) {
    GdkContentFormats *has = gdk_clipboard_get_formats(from);
    for (; p->step < READ_ALL; p->step++) {
        if (p->step == READ_HTML && gdk_content_formats_contain_mime_type(has, HTML[0])) {
            gdk_clipboard_read_async(from, (const char **)HTML, G_PRIORITY_DEFAULT, NULL, on_stream, p);
            return;
        }
        if (p->step == READ_FILES && (gdk_content_formats_contain_gtype(has, GDK_TYPE_FILE_LIST) || gdk_content_formats_contain_mime_type(has, "text/uri-list"))) {
            gdk_clipboard_read_value_async(from, GDK_TYPE_FILE_LIST, G_PRIORITY_DEFAULT, NULL, on_files, p);
            return;
        }
        if (p->step == READ_TEXT && (gdk_content_formats_contain_gtype(has, G_TYPE_STRING) || gdk_content_formats_contain_mime_type(has, "text/plain") || gdk_content_formats_contain_mime_type(has, "text/plain;charset=utf-8"))) {
            gdk_clipboard_read_text_async(from, NULL, on_text, p);
            return;
        }
        if (p->step == READ_PICTURE && !p->shown) {
            const char *kinds[G_N_ELEMENTS(PICTURES) + 1] = {NULL};
            int n = 0;
            for (guint i = 0; i < G_N_ELEMENTS(PICTURES); i++) if (gdk_content_formats_contain_mime_type(has, PICTURES[i].kind)) kinds[n++] = PICTURES[i].kind;
            if (n) {
                gdk_clipboard_read_async(from, kinds, G_PRIORITY_DEFAULT, NULL, on_stream, p);
                return;
            }
        }
    }
    BnView *v = bn_find(p->id);
    if (v && v->born == p->born) {
        bn_push((BnEvent){.kind = BN_EV_PASTED, .id = p->id, .text = p->parts->str});
        if (p->text) bn_push((BnEvent){.kind = BN_EV_PASTE, .id = p->id, .text = p->text});
    }
    g_free(p->text);
    g_string_free(p->parts, TRUE);
    g_free(p);
}

void bn_paste_all(BnView *v, GdkClipboard *from) {
    Paste *p = g_new0(Paste, 1);
    p->id = v->id;
    p->born = v->born;
    p->most = v->paste_most;
    p->parts = g_string_new(NULL);
    if (!(v->tells & BN_HOLDS_PASTE)) p->text = g_strdup("");
    read_next(from, p);
}
