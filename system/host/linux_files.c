/* Ported from nsh crates/nsh-platform-linux/src/file_requests.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * File dialogs, opening things, message boxes and recent files, through GTK, which goes through the
 * desktop's portal where there is one. */
#define _DEFAULT_SOURCE /* realpath */
#include "linux.h"
#include <glib/gstdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static GFile *file_or_null(const char *path) { return *path ? g_file_new_for_path(path) : NULL; }

/* Whether the person closed the dialog, which is an answer and no failure. */
static gboolean was_dismissed(const GError *error) {
    return g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED) ||
           g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_CANCELLED);
}

static void tell_files(char *tag, GListModel *files, GFile *file, GError *error) {
    g_autofree char *owned = tag;
    if (error && !was_dismissed(error)) {
        failed_with(tag, error);
        return;
    }
    g_clear_error(&error);
    guint n = files ? g_list_model_get_n_items(files) : file ? 1 : 0;
    g_autoptr(GPtrArray) paths = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < n; i++) {
        g_autoptr(GFile) one = files ? g_list_model_get_item(files, i) : g_object_ref(file);
        char *path = g_file_get_path(one);
        if (path) g_ptr_array_add(paths, path);
    }
    if (n > 0 && paths->len == 0) {
        failed(tag, BN_NO_MISSING, "what was picked is not a file on this computer");
    } else {
        Out *o = event(BN_TELL_FILES, tag);
        out_u32(o, paths->len);
        for (guint i = 0; i < paths->len; i++) out_text(o, paths->pdata[i]);
        tell(o);
    }
    g_clear_object(&files);
    g_clear_object(&file);
}

#define ON_FILE(name, finish)                                                     \
    static void name(GObject *dialog, GAsyncResult *result, gpointer tag) {       \
        GError *error = NULL;                                                     \
        GFile *file = finish(GTK_FILE_DIALOG(dialog), result, &error);            \
        tell_files(tag, NULL, file, error);                                       \
    }
#define ON_FILES(name, finish)                                                    \
    static void name(GObject *dialog, GAsyncResult *result, gpointer tag) {       \
        GError *error = NULL;                                                     \
        GListModel *files = finish(GTK_FILE_DIALOG(dialog), result, &error);      \
        tell_files(tag, files, NULL, error);                                      \
    }
ON_FILE(on_opened, gtk_file_dialog_open_finish)
ON_FILE(on_saved, gtk_file_dialog_save_finish)
ON_FILE(on_folder, gtk_file_dialog_select_folder_finish)
ON_FILES(on_several, gtk_file_dialog_open_multiple_finish)
ON_FILES(on_folders, gtk_file_dialog_select_multiple_folders_finish)

static void ask_dialog(uint8_t kind, const char *tag, In *in) {
    g_autoptr(GtkFileDialog) dialog = gtk_file_dialog_new();
    g_autofree char *title = in_text(in), *button = in_text(in), *folder = in_text(in), *name = in_text(in);
    if (*title) gtk_file_dialog_set_title(dialog, title);
    g_autofree char *accept = plain_label(button);
    if (*accept) gtk_file_dialog_set_accept_label(dialog, accept);
    g_autoptr(GFile) start = file_or_null(folder);
    if (start) gtk_file_dialog_set_initial_folder(dialog, start);
    if (*name) gtk_file_dialog_set_initial_name(dialog, name);
    g_autoptr(GListStore) filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    for (uint32_t n = in_u32(in); n > 0 && in->at < in->end; n--) {
        g_autoptr(GtkFileFilter) filter = gtk_file_filter_new();
        g_autofree char *label = in_text(in);
        gtk_file_filter_set_name(filter, label);
        g_auto(GStrv) extensions = in_texts(in);
        for (int i = 0; extensions[i]; i++) gtk_file_filter_add_suffix(filter, extensions[i]);
        g_list_store_append(filters, filter);
        if (g_list_model_get_n_items(G_LIST_MODEL(filters)) == 1) gtk_file_dialog_set_default_filter(dialog, filter);
    }
    if (g_list_model_get_n_items(G_LIST_MODEL(filters))) gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    GtkWindow *over = app_window();
    char *data = g_strdup(tag);
    if (kind == BN_ASK_SAVE) {
        gtk_file_dialog_save(dialog, over, NULL, on_saved, data);
        return;
    }
    gboolean folders = in_u8(in), several = in_u8(in);
    if (folders && several) gtk_file_dialog_select_multiple_folders(dialog, over, NULL, on_folders, data);
    else if (folders) gtk_file_dialog_select_folder(dialog, over, NULL, on_folder, data);
    else if (several) gtk_file_dialog_open_multiple(dialog, over, NULL, on_several, data);
    else gtk_file_dialog_open(dialog, over, NULL, on_opened, data);
}

/* --- Pictures: a dialog for them, and each made ready as macos_files.m does --- */

typedef struct {
    char *tag;
    uint32_t limit, largest; /* 0 for any size */
    double quality;          /* below 0 if none was asked for */
    gboolean keeps;
    GPtrArray *files; /* GFile */
} Pick;

static void pick_free(Pick *p) {
    g_free(p->tag);
    g_clear_pointer(&p->files, g_ptr_array_unref);
    g_free(p);
}

/* Adds what BN_TELL_PICTURES says of one picture: its path, name, type, width and height. The person's own file if it
 * will do, else one made of it. FALSE if it cannot be read. */
static gboolean make_ready(const char *path, const Pick *pick, Out *out) {
    int width = 0, height = 0;
    GdkPixbufFormat *format = gdk_pixbuf_get_file_info(path, &width, &height);
    g_autoptr(GdkPixbuf) read = format ? gdk_pixbuf_new_from_file(path, NULL) : NULL;
    if (!read) return FALSE;
    g_auto(GStrv) types = gdk_pixbuf_format_get_mime_types(format);
    g_autofree char *kind = gdk_pixbuf_format_get_name(format), *name = g_path_get_basename(path);
    const char *turned = gdk_pixbuf_get_option(read, "orientation");
    g_autoptr(GdkPixbuf) upright = gdk_pixbuf_apply_embedded_orientation(read);
    width = gdk_pixbuf_get_width(upright), height = gdk_pixbuf_get_height(upright);
    gboolean jpeg = !strcmp(kind, "jpeg"), png = !strcmp(kind, "png"), common = jpeg || png || !strcmp(kind, "gif") || !strcmp(kind, "webp");
    gboolean too_large = pick->largest && (uint32_t)MAX(width, height) > pick->largest;
    g_autofree char *made = NULL;
    const char *mime = types[0];
    if (too_large || (turned && atoi(turned) > 1) || (!common && !pick->keeps) || (jpeg && pick->quality >= 0)) {
        g_autoptr(GdkPixbuf) image = g_object_ref(upright);
        if (too_large) {
            double by = (double)pick->largest / MAX(width, height);
            width = MAX(1, (int)(width * by + 0.5)), height = MAX(1, (int)(height * by + 0.5));
            g_object_unref(image);
            image = gdk_pixbuf_scale_simple(upright, width, height, GDK_INTERP_BILINEAR);
        }
        g_autofree char *folder = g_dir_make_tmp("blood-pictures-XXXXXX", NULL), *stem = g_strdup(name);
        char *dot = strrchr(stem, '.');
        if (dot && dot != stem) *dot = 0;
        g_autofree char *called = g_strconcat(stem, png ? ".png" : ".jpg", NULL);
        if (!folder || !image) return FALSE;
        made = g_build_filename(folder, called, NULL);
        char quality[8];
        g_snprintf(quality, sizeof quality, "%d", pick->quality >= 0 ? (int)(MIN(pick->quality, 1) * 100 + 0.5) : 90);
        gboolean saved = png ? gdk_pixbuf_save(image, made, "png", NULL, NULL) : gdk_pixbuf_save(image, made, "jpeg", NULL, "quality", quality, NULL);
        if (!saved) return FALSE;
        g_free(name);
        name = g_steal_pointer(&called);
        mime = png ? "image/png" : "image/jpeg";
    }
    out_text(out, made ? made : path);
    out_text(out, name);
    out_text(out, mime);
    out_u32(out, (uint32_t)width);
    out_u32(out, (uint32_t)height);
    return TRUE;
}

/* Reading and writing large pictures takes a while, which the window does not wait for. */
static void ready_thread(GTask *task, gpointer source, gpointer data, GCancellable *cancel) {
    (void)source, (void)cancel;
    Pick *p = data;
    g_autoptr(GByteArray) all = g_byte_array_new();
    uint32_t count = 0;
    for (guint i = 0; i < p->files->len && count < p->limit; i++) {
        g_autofree char *path = g_file_get_path(p->files->pdata[i]);
        if (path && make_ready(path, p, all)) count++;
    }
    if (p->files->len && !count) failed(p->tag, BN_NO_INVALID, "none of these files is a picture that can be read");
    else {
        Out *o = event(BN_TELL_PICTURES, p->tag);
        out_u32(o, count);
        g_byte_array_append(o, all->data, all->len);
        tell(o);
    }
    g_task_return_boolean(task, TRUE);
}

static void on_picked(GObject *dialog, GAsyncResult *result, gpointer data) {
    Pick *p = data;
    GError *error = NULL;
    if (p->limit > 1) {
        g_autoptr(GListModel) files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(dialog), result, &error);
        for (guint i = 0; files && i < g_list_model_get_n_items(files); i++) g_ptr_array_add(p->files, g_list_model_get_item(files, i));
    } else {
        GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(dialog), result, &error);
        if (file) g_ptr_array_add(p->files, file);
    }
    if (error && !was_dismissed(error)) {
        failed_with(p->tag, error);
        pick_free(p);
        return;
    }
    g_clear_error(&error);
    g_autoptr(GTask) task = g_task_new(NULL, NULL, NULL, NULL);
    g_task_set_task_data(task, p, (GDestroyNotify)pick_free);
    g_task_run_in_thread(task, ready_thread);
}

void pictures_ask(const char *tag, In *in) {
    Pick *p = g_new0(Pick, 1);
    p->tag = g_strdup(tag);
    p->limit = in_u32(in);
    p->largest = in_u32(in);
    gboolean has_quality = in_u8(in);
    p->quality = has_quality ? MAX(in_f64(in), 0) : -1;
    p->keeps = in_u8(in);
    p->files = g_ptr_array_new_with_free_func(g_object_unref);
    g_autoptr(GtkFileDialog) dialog = gtk_file_dialog_new();
    g_autoptr(GtkFileFilter) filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Pictures");
    static const char *const endings[] = {"jpg", "jpeg", "png", "gif", "webp", "bmp", "tif", "tiff", "heic", "heif", "avif"};
    for (size_t i = 0; i < G_N_ELEMENTS(endings); i++) gtk_file_filter_add_suffix(filter, endings[i]);
    g_autoptr(GListStore) filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    gtk_file_dialog_set_default_filter(dialog, filter);
    if (p->limit > 1) gtk_file_dialog_open_multiple(dialog, app_window(), NULL, on_picked, p);
    else gtk_file_dialog_open(dialog, app_window(), NULL, on_picked, p);
}

/* --- Opening things --- */

static void tell_whether(char *tag, gboolean ok, GError *error) {
    if (ok) done(tag);
    else if (error && !was_dismissed(error)) failed_with(tag, g_steal_pointer(&error));
    else failed(tag, BN_NO_DENIED, "no app was chosen to open it");
    g_clear_error(&error);
    g_free(tag);
}

static void on_url(GObject *launcher, GAsyncResult *result, gpointer tag) {
    GError *error = NULL;
    gboolean ok = gtk_uri_launcher_launch_finish(GTK_URI_LAUNCHER(launcher), result, &error);
    tell_whether(tag, ok, error);
}
static void on_path(GObject *launcher, GAsyncResult *result, gpointer tag) {
    GError *error = NULL;
    gboolean ok = gtk_file_launcher_launch_finish(GTK_FILE_LAUNCHER(launcher), result, &error);
    tell_whether(tag, ok, error);
}
static void on_revealed(GObject *launcher, GAsyncResult *result, gpointer tag) {
    GError *error = NULL;
    gboolean ok = gtk_file_launcher_open_containing_folder_finish(GTK_FILE_LAUNCHER(launcher), result, &error);
    if (ok || was_dismissed(error)) {
        tell_whether(tag, ok, error);
        return;
    }
    /* No file manager that can point at a file: opening the folder is the next best. */
    g_autoptr(GFile) folder = g_file_get_parent(gtk_file_launcher_get_file(GTK_FILE_LAUNCHER(launcher)));
    g_autoptr(GtkFileLauncher) next = folder ? gtk_file_launcher_new(folder) : NULL;
    if (!next) {
        tell_whether(tag, FALSE, error);
        return;
    }
    g_clear_error(&error);
    gtk_file_launcher_launch(next, app_window(), NULL, on_path, tag);
}
/* GIO does not say where a file went. The trash specification does where it can go: below the user's data for the disk
 * that has them, else at the top of its own disk. Moving it there renames it, so it is the file with the same number,
 * and the note beside it names the place that it came from. */
typedef struct {
    char *tag, *from; /* `from` with the links of its folders followed, or NULL if the app did not ask where */
    dev_t disk;
    ino_t number;
} Trashed;

static char *real_folder_of(const char *path) {
    g_autofree char *folder = g_path_get_dirname(path), *name = g_path_get_basename(path);
    char *real = realpath(folder, NULL), *whole = g_build_filename(real ? real : folder, name, NULL);
    free(real);
    return whole;
}

/* Adds what lies in this trash and is that file. `top` is what the notes there write their relative paths from. */
static void look_in(const char *trash, const char *top, const Trashed *t, GPtrArray *found) {
    g_autofree char *files = g_build_filename(trash, "files", NULL);
    GDir *dir = g_dir_open(files, 0, NULL);
    for (const char *name; dir && (name = g_dir_read_name(dir));) {
        g_autofree char *at = g_build_filename(files, name, NULL);
        GStatBuf st;
        if (g_lstat(at, &st) || st.st_dev != t->disk || st.st_ino != t->number) continue;
        g_autofree char *called = g_strconcat(name, ".trashinfo", NULL), *note = g_build_filename(trash, "info", called, NULL);
        g_autoptr(GKeyFile) info = g_key_file_new();
        if (!g_key_file_load_from_file(info, note, G_KEY_FILE_NONE, NULL)) continue;
        g_autofree char *written = g_key_file_get_string(info, "Trash Info", "Path", NULL);
        g_autofree char *path = written ? g_uri_unescape_string(written, NULL) : NULL;
        if (!path) continue;
        g_autofree char *whole = g_path_is_absolute(path) ? g_strdup(path) : g_build_filename(top, path, NULL);
        g_autofree char *real = real_folder_of(whole);
        if (!strcmp(real, t->from)) g_ptr_array_add(found, g_steal_pointer(&at));
    }
    if (dir) g_dir_close(dir);
}

/* Where the file lies now, or NULL if that cannot be said for certain, as with a trash that a portal keeps. */
static char *where_it_went(const Trashed *t) {
    g_autoptr(GPtrArray) found = g_ptr_array_new_with_free_func(g_free);
    g_autofree char *home = g_build_filename(g_get_user_data_dir(), "Trash", NULL);
    look_in(home, g_get_user_data_dir(), t, found);
    /* The top of its disk: the last folder above it that is on the same one. */
    g_autofree char *top = g_path_get_dirname(t->from);
    for (;;) {
        g_autofree char *above = g_path_get_dirname(top);
        GStatBuf st;
        if (!strcmp(above, top) || g_stat(above, &st) || st.st_dev != t->disk) break;
        g_free(top);
        top = g_steal_pointer(&above);
    }
    g_autofree char *user = g_strdup_printf("%u", (unsigned)getuid()), *own = g_strconcat(".Trash-", user, NULL);
    g_autofree char *shared = g_build_filename(top, ".Trash", user, NULL), *alone = g_build_filename(top, own, NULL);
    look_in(shared, top, t, found);
    look_in(alone, top, t, found);
    return found->len == 1 ? g_strdup(found->pdata[0]) : NULL;
}

static void on_trashed(GObject *file, GAsyncResult *result, gpointer data) {
    Trashed *t = data;
    GError *error = NULL;
    gboolean ok = g_file_trash_finish(G_FILE(file), result, &error);
    g_autofree char *went = ok && t->from ? where_it_went(t) : NULL;
    if (went) {
        Out *o = event(BN_TELL_FILES, t->tag);
        out_u32(o, 1);
        out_text(o, went);
        tell(o);
        g_free(t->tag);
    } else tell_whether(t->tag, ok, error);
    g_free(t->from);
    g_free(t);
}

void files_ask(uint8_t kind, const char *tag, In *in) {
    if (kind == BN_ASK_OPEN || kind == BN_ASK_SAVE) {
        ask_dialog(kind, tag, in);
        return;
    }
    g_autofree char *what = in_text(in);
    if (kind == BN_ASK_OPEN_URL) {
        g_autofree char *scheme = g_uri_parse_scheme(what);
        if (!scheme) {
            failed(tag, BN_NO_INVALID, "“%s” is not a URL", what);
            return;
        }
        g_autoptr(GtkUriLauncher) launcher = gtk_uri_launcher_new(what);
        gtk_uri_launcher_launch(launcher, app_window(), NULL, on_url, g_strdup(tag));
        return;
    }
    g_autoptr(GFile) file = g_file_new_for_path(what);
    /* A portal would only say that something went wrong. */
    if (!g_file_query_exists(file, NULL)) {
        failed(tag, BN_NO_MISSING, "there is no “%s”", what);
        return;
    }
    if (kind == BN_ASK_TRASH) {
        Trashed *t = g_new0(Trashed, 1);
        t->tag = g_strdup(tag);
        GStatBuf st;
        /* A flag behind the path: whether the app wants to know where it lies then. */
        if (in_u8(in) && !g_lstat(what, &st)) {
            t->from = real_folder_of(what);
            t->disk = st.st_dev;
            t->number = st.st_ino;
        }
        g_file_trash_async(file, G_PRIORITY_DEFAULT, NULL, on_trashed, t);
        return;
    }
    g_autoptr(GtkFileLauncher) launcher = gtk_file_launcher_new(file);
    if (kind == BN_ASK_REVEAL) gtk_file_launcher_open_containing_folder(launcher, app_window(), NULL, on_revealed, g_strdup(tag));
    else gtk_file_launcher_launch(launcher, app_window(), NULL, on_path, g_strdup(tag));
}

/* --- Message boxes --- */

/* The latest open one of each tag, with what takes it away. */
static GHashTable *boxes;

typedef struct {
    char *tag;
    GCancellable *cancel;
} Box;

static void on_chosen(GObject *dialog, GAsyncResult *result, gpointer data) {
    Box *box = data;
    g_autofree char *tag = box->tag;
    if (g_hash_table_lookup(boxes, tag) == box->cancel) g_hash_table_remove(boxes, tag);
    gboolean taken = g_cancellable_is_cancelled(box->cancel);
    g_object_unref(box->cancel);
    g_free(box);
    g_autoptr(GError) error = NULL;
    int button = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(dialog), result, &error);
    /* A box without a cancel button that is closed gives an error, and one without buttons only closes. */
    const char *const *buttons = gtk_alert_dialog_get_buttons(GTK_ALERT_DIALOG(dialog));
    Out *o = event(BN_TELL_CHOSEN, tag);
    out_u32(o, error || button < 0 || !buttons || !buttons[0] ? BN_SYS_NONE : (uint32_t)button);
    out_text(o, "");
    tell(o);
    if (taken) done(tag);
}

void alert_close(const char *tag) {
    GCancellable *c = boxes ? g_hash_table_lookup(boxes, tag) : NULL;
    if (c && !g_cancellable_is_cancelled(c)) g_cancellable_cancel(c);
    else failed(tag, BN_NO_MISSING, "no message box of this name is open");
}

void alert_ask(const char *tag, In *in) {
    g_autofree char *title = in_text(in), *text = in_text(in);
    g_auto(GStrv) buttons = in_texts(in);
    uint32_t cancel = in_u32(in), preferred = in_u32(in);
    if (in_u8(in)) {
        failed(tag, BN_NO_UNAVAILABLE, "a message box on Linux has no field to type in");
        return;
    }
    uint32_t destructive = in_u32(in);
    for (int i = 0; buttons[i]; i++) {
        char *written = buttons[i];
        buttons[i] = plain_label(written);
        g_free(written);
    }
    g_autoptr(GtkAlertDialog) dialog = g_object_new(GTK_TYPE_ALERT_DIALOG, "message", title, "detail", text, "modal", TRUE, NULL);
    if (buttons[0]) gtk_alert_dialog_set_buttons(dialog, (const char *const *)buttons);
    /* A number of no button stands for none. GTK would give it back as if somebody had pressed it. */
    guint count = g_strv_length(buttons);
    if (cancel < count) gtk_alert_dialog_set_cancel_button(dialog, (int)cancel);
    /* Without a button for Enter the first one would get it, which must not be the one that loses something. */
    if (preferred >= count && destructive < count) {
        preferred = cancel;
        for (guint i = count; (preferred >= count || preferred == destructive) && i-- > 0;) preferred = i;
    }
    if (preferred < count) gtk_alert_dialog_set_default_button(dialog, (int)preferred);
    Box *box = g_new(Box, 1);
    *box = (Box){g_strdup(tag), g_cancellable_new()};
    if (!boxes) boxes = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g_hash_table_insert(boxes, g_strdup(tag), box->cancel);
    gtk_alert_dialog_choose(dialog, app_window(), box->cancel, on_chosen, box);
}

/* --- Recent files: the list that GTK's and most other desktops' apps share --- */

static gint64 used_at(GtkRecentInfo *info) {
    GDateTime *at = gtk_recent_info_get_modified(info), *seen = gtk_recent_info_get_visited(info);
    gint64 a = at ? g_date_time_to_unix_usec(at) : 0, b = seen ? g_date_time_to_unix_usec(seen) : 0;
    return MAX(a, b);
}

static int later_first(gconstpointer a, gconstpointer b) {
    gint64 x = used_at((GtkRecentInfo *)a), y = used_at((GtkRecentInfo *)b);
    return x < y ? 1 : x > y ? -1 : 0;
}

static void tell_recent(const char *tag) {
    GList *all = g_list_sort(gtk_recent_manager_get_items(gtk_recent_manager_get_default()), later_first);
    g_autoptr(GPtrArray) kept = g_ptr_array_new();
    for (GList *l = all; l; l = l->next)
        if (gtk_recent_info_is_local(l->data) && gtk_recent_info_exists(l->data)) g_ptr_array_add(kept, l->data);
    Out *o = event(BN_TELL_RECENT, tag);
    out_u32(o, kept->len);
    for (guint i = 0; i < kept->len; i++) {
        GtkRecentInfo *info = kept->pdata[i];
        g_autofree char *path = g_filename_from_uri(gtk_recent_info_get_uri(info), NULL, NULL);
        out_text(o, path);
        out_text(o, gtk_recent_info_get_mime_type(info));
        out_f64(o, (double)used_at(info) / 1000.0);
    }
    tell(o);
    g_list_free_full(all, (GDestroyNotify)gtk_recent_info_unref);
}

void recent_ask(const char *tag, In *in) {
    GtkRecentManager *manager = gtk_recent_manager_get_default();
    uint8_t change = in_u8(in);
    g_autofree char *path = change == 1 || change == 2 ? in_text(in) : NULL;
    g_autoptr(GError) error = NULL;
    g_autofree char *uri = path ? g_filename_to_uri(path, NULL, &error) : NULL;
    if (path && !uri) {
        failed(tag, BN_NO_INVALID, "“%s” is not an absolute path", path);
        return;
    }
    if (change == 1) {
        g_autofree char *type = in_text(in), *command = g_strconcat(app_id, " %u", NULL);
        GtkRecentData data = {.mime_type = type, .app_name = app_name, .app_exec = command};
        gtk_recent_manager_add_full(manager, uri, &data);
    } else if (change == 2) {
        gtk_recent_manager_remove_item(manager, uri, NULL);
    } else if (change == 3) {
        GList *all = gtk_recent_manager_get_items(manager);
        for (GList *l = all; l; l = l->next) {
            gsize used_by = 0;
            g_strfreev(gtk_recent_info_get_applications(l->data, &used_by));
            /* GTK takes a file off the list whole, so one that another app used too stays. */
            if (used_by == 1 && gtk_recent_info_has_application(l->data, app_name))
                gtk_recent_manager_remove_item(manager, gtk_recent_info_get_uri(l->data), NULL);
        }
        g_list_free_full(all, (GDestroyNotify)gtk_recent_info_unref);
    }
    /* GTK writes a change down a while later, which an app that ends now would not see. This writes it. */
    if (change) g_signal_emit_by_name(manager, "changed");
    tell_recent(tag);
}
