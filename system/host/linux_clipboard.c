/* Ported from nsh crates/nsh-platform-linux/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * The clipboard. What the app copied stays its own: other apps fetch it when they paste. */
#include "linux.h"

static GdkClipboard *clipboard(void) { return gdk_display_get_clipboard(gdk_display_get_default()); }

/* Whether the clipboard has something GTK can turn into `type`. */
static gboolean has(GType type) {
    GdkContentFormats *formats = gdk_content_formats_ref(gdk_clipboard_get_formats(clipboard()));
    formats = gdk_content_formats_union_deserialize_gtypes(formats);
    gboolean found = gdk_content_formats_contain_gtype(formats, type);
    gdk_content_formats_unref(formats);
    return found;
}

static void tell_has(const char *tag, gboolean has) {
    Out *o = event(BN_TELL_HAS, tag);
    out_u8(o, has);
    tell(o);
}

/* An event that says there is nothing: no text, no image or no files. */
static void tell_none(uint8_t kind, const char *tag) {
    Out *o = event(kind, tag);
    if (kind == BN_TELL_FILES) out_u32(o, 0);
    else out_u8(o, 0);
    tell(o);
}

/* --- Reading text: the HTML first, then the plain text --- */

typedef struct {
    char *tag, *html;
} Paste;

/* The text of a page from another app, which may be in UTF-16 with a mark at the start. */
static char *html_text(const char *bytes, gsize len) {
    const guint8 *b = (const guint8 *)bytes;
    if (len >= 2 && ((b[0] == 0xff && b[1] == 0xfe) || (b[0] == 0xfe && b[1] == 0xff)))
        return g_convert(bytes, (gssize)(len - len % 2), "UTF-8", "UTF-16", NULL, NULL, NULL);
    if (len >= 3 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf) bytes += 3, len -= 3;
    while (len > 0 && !bytes[len - 1]) len--;
    return g_utf8_make_valid(bytes, (gssize)len);
}

static void on_text(GObject *from, GAsyncResult *result, gpointer data) {
    Paste *p = data;
    GError *error = NULL;
    g_autofree char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(from), result, &error);
    if (!text && !p->html) {
        failed_with(p->tag, error);
    } else {
        g_clear_error(&error);
        Out *o = event(BN_TELL_TEXT, p->tag);
        out_u8(o, 1);
        out_text(o, text);
        out_u8(o, p->html != NULL);
        if (p->html) out_text(o, p->html);
        tell(o);
    }
    g_free(p->tag);
    g_free(p->html);
    g_free(p);
}

static void read_text(Paste *p) { gdk_clipboard_read_text_async(clipboard(), NULL, on_text, p); }

static void on_html_read(GObject *memory, GAsyncResult *result, gpointer data) {
    Paste *p = data;
    GMemoryOutputStream *stream = G_MEMORY_OUTPUT_STREAM(memory);
    if (g_output_stream_splice_finish(G_OUTPUT_STREAM(memory), result, NULL) >= 0)
        p->html = html_text(g_memory_output_stream_get_data(stream), g_memory_output_stream_get_data_size(stream));
    read_text(p);
}

static void on_html(GObject *from, GAsyncResult *result, gpointer data) {
    g_autoptr(GInputStream) stream = gdk_clipboard_read_finish(GDK_CLIPBOARD(from), result, NULL, NULL);
    if (!stream) {
        read_text(data);
        return;
    }
    g_autoptr(GOutputStream) memory = g_memory_output_stream_new_resizable();
    g_output_stream_splice_async(memory, stream, G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET,
                                 G_PRIORITY_DEFAULT, NULL, on_html_read, data);
}

static void paste_text(const char *tag) {
    static const char *types[] = {"text/html", NULL};
    gboolean has_html = gdk_content_formats_contain_mime_type(gdk_clipboard_get_formats(clipboard()), types[0]);
    if (!has_html && !has(G_TYPE_STRING)) {
        tell_none(BN_TELL_TEXT, tag);
        return;
    }
    Paste *p = g_new0(Paste, 1);
    p->tag = g_strdup(tag);
    if (has_html) gdk_clipboard_read_async(clipboard(), types, G_PRIORITY_DEFAULT, NULL, on_html, p);
    else read_text(p);
}

/* --- Reading images and files --- */

static void on_image(GObject *from, GAsyncResult *result, gpointer data) {
    g_autofree char *tag = data;
    GError *error = NULL;
    g_autoptr(GdkTexture) texture = gdk_clipboard_read_texture_finish(GDK_CLIPBOARD(from), result, &error);
    if (!texture) {
        failed_with(tag, error);
        return;
    }
    g_autoptr(GBytes) png = gdk_texture_save_to_png_bytes(texture);
    Out *o = event(BN_TELL_IMAGE, tag);
    out_u8(o, 1);
    out_bytes(o, g_bytes_get_data(png, NULL), g_bytes_get_size(png));
    tell(o);
}

static void on_files(GObject *from, GAsyncResult *result, gpointer data) {
    g_autofree char *tag = data;
    GError *error = NULL;
    const GValue *value = gdk_clipboard_read_value_finish(GDK_CLIPBOARD(from), result, &error);
    if (!value) {
        failed_with(tag, error);
        return;
    }
    g_autoptr(GSList) files = gdk_file_list_get_files(g_value_get_boxed(value));
    g_autoptr(GPtrArray) paths = g_ptr_array_new_with_free_func(g_free);
    for (GSList *l = files; l; l = l->next) {
        char *path = g_file_get_path(l->data);
        if (path) g_ptr_array_add(paths, path);
    }
    Out *o = event(BN_TELL_FILES, tag);
    out_u32(o, paths->len);
    for (guint i = 0; i < paths->len; i++) out_text(o, paths->pdata[i]);
    tell(o);
}

/* --- Data of any kind --- */

typedef struct {
    char *tag, *kind;
} Wanted;

static void tell_data(const char *tag, const char *kind, const void *bytes, gsize len, gboolean found) {
    Out *o = event(BN_TELL_DATA, tag);
    out_text(o, kind);
    out_u8(o, found);
    if (found) out_bytes(o, bytes, len);
    tell(o);
}

static void free_wanted(Wanted *w) {
    g_free(w->tag);
    g_free(w->kind);
    g_free(w);
}

static void on_data_read(GObject *memory, GAsyncResult *result, gpointer data) {
    Wanted *w = data;
    GError *error = NULL;
    GMemoryOutputStream *stream = G_MEMORY_OUTPUT_STREAM(memory);
    if (g_output_stream_splice_finish(G_OUTPUT_STREAM(memory), result, &error) < 0) failed_with(w->tag, error);
    else tell_data(w->tag, w->kind, g_memory_output_stream_get_data(stream), g_memory_output_stream_get_data_size(stream), TRUE);
    free_wanted(w);
}

static void on_data(GObject *from, GAsyncResult *result, gpointer data) {
    Wanted *w = data;
    GError *error = NULL;
    g_autoptr(GInputStream) stream = gdk_clipboard_read_finish(GDK_CLIPBOARD(from), result, NULL, &error);
    if (!stream) {
        failed_with(w->tag, error);
        free_wanted(w);
        return;
    }
    g_autoptr(GOutputStream) memory = g_memory_output_stream_new_resizable();
    g_output_stream_splice_async(memory, stream, G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET,
                                 G_PRIORITY_DEFAULT, NULL, on_data_read, w);
}

static void paste_data(const char *tag, In *in) {
    g_autofree char *kind = in_text(in);
    if (!gdk_content_formats_contain_mime_type(gdk_clipboard_get_formats(clipboard()), kind)) {
        tell_data(tag, kind, NULL, 0, FALSE);
        return;
    }
    Wanted *w = g_new0(Wanted, 1);
    w->tag = g_strdup(tag);
    w->kind = g_steal_pointer(&kind);
    const char *types[] = {w->kind, NULL};
    gdk_clipboard_read_async(clipboard(), types, G_PRIORITY_DEFAULT, NULL, on_data, w);
}

/* --- Writing --- */

static void put(const char *tag, GdkContentProvider *what) {
    if (gdk_clipboard_set_content(clipboard(), what)) done(tag);
    else failed(tag, BN_NO_BROKEN, "the clipboard did not take it");
    g_object_unref(what);
}

static void copy_text(const char *tag, In *in) {
    g_autofree char *text = in_text(in), *html = in_u8(in) ? in_text(in) : NULL;
    GdkContentProvider *plain = gdk_content_provider_new_typed(G_TYPE_STRING, text);
    if (!html) {
        put(tag, plain);
        return;
    }
    g_autoptr(GBytes) bytes = g_bytes_new(html, strlen(html));
    GdkContentProvider *both[] = {gdk_content_provider_new_for_bytes("text/html", bytes), plain};
    put(tag, gdk_content_provider_new_union(both, 2));
}

static void copy_image(const char *tag, In *in) {
    g_autoptr(GBytes) bytes = in_bytes(in);
    GError *error = NULL;
    g_autoptr(GdkTexture) texture = gdk_texture_new_from_bytes(bytes, &error);
    if (texture) put(tag, gdk_content_provider_new_typed(GDK_TYPE_TEXTURE, texture));
    else failed_with(tag, error);
}

static void copy_data(const char *tag, In *in) {
    uint32_t count = in_u32(in);
    g_autoptr(GPtrArray) all = g_ptr_array_new();
    for (; count > 0 && in->at < in->end; count--) {
        g_autofree char *kind = in_text(in);
        g_autoptr(GBytes) bytes = in_bytes(in);
        g_ptr_array_add(all, gdk_content_provider_new_for_bytes(kind, bytes));
    }
    put(tag, gdk_content_provider_new_union((GdkContentProvider **)all->pdata, all->len));
}

static void copy_files(const char *tag, In *in) {
    g_auto(GStrv) paths = in_texts(in);
    if (!paths[0]) {
        failed(tag, BN_NO_INVALID, "there are no files to copy");
        return;
    }
    g_autoptr(GPtrArray) files = g_ptr_array_new_with_free_func(g_object_unref);
    for (int i = 0; paths[i]; i++) {
        if (!g_path_is_absolute(paths[i])) {
            failed(tag, BN_NO_INVALID, "“%s” is not an absolute path", paths[i]);
            return;
        }
        g_ptr_array_add(files, g_file_new_for_path(paths[i]));
    }
    GdkFileList *list = gdk_file_list_new_from_array((GFile **)files->pdata, files->len);
    put(tag, gdk_content_provider_new_typed(GDK_TYPE_FILE_LIST, list));
    g_boxed_free(GDK_TYPE_FILE_LIST, list);
}

void clipboard_ask(uint8_t kind, const char *tag, In *in) {
    switch (kind) {
    case BN_ASK_COPY: copy_text(tag, in); break;
    case BN_ASK_COPY_IMAGE: copy_image(tag, in); break;
    case BN_ASK_COPY_FILES: copy_files(tag, in); break;
    case BN_ASK_COPY_DATA: copy_data(tag, in); break;
    case BN_ASK_PASTE_DATA: paste_data(tag, in); break;
    case BN_ASK_PASTE: paste_text(tag); break;
    case BN_ASK_PASTE_IMAGE:
        if (has(GDK_TYPE_TEXTURE)) gdk_clipboard_read_texture_async(clipboard(), NULL, on_image, g_strdup(tag));
        else tell_none(BN_TELL_IMAGE, tag);
        break;
    case BN_ASK_PASTE_FILES:
        if (has(GDK_TYPE_FILE_LIST))
            gdk_clipboard_read_value_async(clipboard(), GDK_TYPE_FILE_LIST, G_PRIORITY_DEFAULT, NULL, on_files, g_strdup(tag));
        else tell_none(BN_TELL_FILES, tag);
        break;
    case BN_ASK_HAS_TEXT: tell_has(tag, has(G_TYPE_STRING)); break;
    case BN_ASK_HAS_IMAGE: tell_has(tag, has(GDK_TYPE_TEXTURE)); break;
    default: break;
    }
}

/* --- The end: a clipboard manager, where there is one, takes what the app copied --- */

static gboolean storing;
static gboolean is_storing(void) { return storing; }
static void on_stored(GObject *from, GAsyncResult *result, gpointer data) {
    (void)data;
    gdk_clipboard_store_finish(GDK_CLIPBOARD(from), result, NULL);
    storing = FALSE;
}

void clipboard_stop(void) {
    if (!gdk_display_get_default() || !gdk_clipboard_is_local(clipboard())) return;
    storing = TRUE;
    gdk_clipboard_store_async(clipboard(), G_PRIORITY_DEFAULT, NULL, on_stored, NULL);
    wait_while(is_storing);
}
