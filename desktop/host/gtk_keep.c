/* Linux host: the pictures and the fonts that the app hands over, and pictures of what a view shows. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* memfd_create */
#endif
#include "gtk_host.h"
#include <fontconfig/fontconfig.h>
#include <pango/pangocairo.h>
#include <pango/pangofc-fontmap.h>
#include <sys/mman.h>
#include <unistd.h>

/* ---- pictures ---- */

static GHashTable *kept; /* by name; NULL for one that cannot be read */
static char *why_not;    /* of the last picture that could not be read */

const char *bn_picture_error(void) { return why_not ? why_not : ""; }

void bn_picture_failed(GError *e, const char *otherwise) {
    g_free(why_not);
    why_not = g_strdup(e ? e->message : otherwise);
    g_clear_error(&e);
}

static void let_go(gpointer t) { if (t) g_object_unref(t); }

void bn_keep_picture(BnStr name, BnPicture p) {
    GBytes *bytes = g_bytes_new(p.bytes, p.len);
    GdkTexture *t = NULL;
    GError *e = NULL;
    if (!p.pixels) t = gdk_texture_new_from_bytes(bytes, &e);
    else if (p.w && p.h) t = gdk_memory_texture_new((int)p.w, (int)p.h, GDK_MEMORY_R8G8B8A8, bytes, (gsize)p.w * 4);
    g_bytes_unref(bytes);
    if (e) { g_warning("the picture %.*s cannot be read: %s", (int)name.len, name.p, e->message); g_error_free(e); }
    if (!kept) kept = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, let_go);
    g_hash_table_insert(kept, bn_dup(name), t);
}

void bn_drop_picture(BnStr name) {
    char *n = bn_dup(name);
    if (kept) g_hash_table_remove(kept, n);
    g_free(n);
}

/* `address` is "kept:", the name, and maybe # with how often it changed, which is there to make it another address. */
GdkTexture *bn_kept_picture(const char *address) {
    const char *from = address + strlen("kept:"), *end = strrchr(from, '#');
    char *name = end ? g_strndup(from, (gsize)(end - from)) : g_strdup(from);
    GdkTexture *t = kept ? g_hash_table_lookup(kept, name) : NULL;
    if (!t) bn_picture_failed(NULL, kept && g_hash_table_contains(kept, name) ? "the platform cannot read this picture" : "no picture is kept under this name");
    g_free(name);
    return t ? g_object_ref(t) : NULL;
}

/* ---- fonts ---- */

/* A face that the app gave a name of its own, and what the font calls itself. */
typedef struct { char *name, *family; int weight, own_weight; gboolean italic, own_italic, any_weight; } Face;
static GPtrArray *faces;

static void drop_face(gpointer data) { Face *f = data; g_free(f->name); g_free(f->family); g_free(f); }

static void add_face(FcPattern *p, BnFont f, const char *name) {
    FcChar8 *family;
    int slant = FC_SLANT_ROMAN;
    double weight = FC_WEIGHT_REGULAR;
    if (FcPatternGetString(p, FC_FAMILY, 0, &family) != FcResultMatch) return;
    FcPatternGetInteger(p, FC_SLANT, 0, &slant);
    Face *n = g_new0(Face, 1);
    /* A font with an axis for it has a range instead of one weight. */
    n->any_weight = FcPatternGetDouble(p, FC_WEIGHT, 0, &weight) == FcResultTypeMismatch;
    n->name = g_strdup(name);
    n->family = g_strdup((const char *)family);
    n->own_weight = n->any_weight ? f.weight ? f.weight : 400 : (int)FcWeightToOpenTypeDouble(weight);
    n->own_italic = slant != FC_SLANT_ROMAN;
    n->weight = f.weight ? f.weight : n->own_weight;
    n->italic = f.slant ? f.slant == 2 : n->own_italic;
    if (f.weight) n->any_weight = FALSE;
    if (!faces) faces = g_ptr_array_new_with_free_func(drop_face);
    /* A later one takes the place of the same face. */
    for (guint i = 0; i < faces->len; i++) {
        Face *was = g_ptr_array_index(faces, i);
        if (g_ascii_strcasecmp(was->name, name) || was->weight != n->weight || was->any_weight != n->any_weight || was->italic != n->italic) continue;
        g_ptr_array_remove_index(faces, i);
        break;
    }
    g_ptr_array_add(faces, n);
}

/* The faces in a file, and with `name` what the app calls them. FALSE if there are none. */
static gboolean add_faces(const char *path, BnFont f, const char *name) {
    FcFontSet *in = FcFontSetCreate();
    gboolean found = in && FcFileScan(in, NULL, NULL, NULL, (const FcChar8 *)path, FcFalse) && in->nfont > 0, varies = FALSE;
    FcBool on;
    /* One with axes is listed once more for each style that it has a name for. */
    for (int i = 0; found && i < in->nfont; i++) varies |= FcPatternGetBool(in->fonts[i], FC_VARIABLE, 0, &on) == FcResultMatch && on;
    for (int i = 0; found && *name && i < in->nfont; i++) {
        if (varies && !(FcPatternGetBool(in->fonts[i], FC_VARIABLE, 0, &on) == FcResultMatch && on)) continue;
        add_face(in->fonts[i], f, name);
    }
    if (in) FcFontSetDestroy(in);
    return found;
}

/* What is wrong with it, or NULL. */
static const char *keep_font(BnFont f, char *name) {
    char *path;
    int fd = -1;
    if (f.bytes) {
        /* Fontconfig reads files alone. This one is nowhere on the disk, and goes with the program. */
        fd = memfd_create("font", MFD_CLOEXEC);
        size_t done = 0;
        while (fd >= 0 && done < f.len) {
            ssize_t n = write(fd, f.bytes + done, f.len - done);
            if (n <= 0) { close(fd); fd = -1; } else done += (size_t)n;
        }
        if (fd < 0) return "there is no memory for this font";
        path = g_strdup_printf("/proc/self/fd/%d", fd);
    } else path = bn_dup(f.path);
    gboolean found = add_faces(path, f, name);
    if (found) bn_add_font(path);
    else if (fd >= 0) close(fd);
    g_free(path);
    return found ? NULL : "there is no font in it that this system can read";
}

gboolean bn_keep_font(BnFont f) {
    char *name = bn_dup(f.family);
    const char *why = keep_font(f, name);
    char *text = g_strdup_printf("%s\x1f%s", name, why ? why : "");
    bn_push((BnEvent){.kind = BN_EV_FONT, .a = !why, .text = text});
    g_free(text);
    g_free(name);
    return !why;
}

/* How far a face is from what is asked for: another slant is worse than any weight. As in CSS, a thin one looks for a
 * thinner one first, and a bold one for a bolder one. */
static int distance(Face *f, int weight, gboolean italic) {
    int by = f->any_weight ? 0 : ABS(f->weight - weight);
    gboolean bolder = weight > 500;
    if (by && (f->weight > weight) != bolder && !(weight == 400 && f->weight == 500)) by += 1000;
    return by + (f->italic != italic ? 10000 : 0);
}

/* The families that `list` names, with those of the font in place of the app's own names, or NULL if there are none in it.
 * What the first of them is becomes the weight and the slant. */
char *bn_real_families(const char *list, int *weight, gboolean *italic) {
    if (!faces) return NULL;
    char **names = g_strsplit(list, ",", -1);
    gboolean any = FALSE;
    for (int i = 0; names[i]; i++) {
        char *name = g_strstrip(names[i]);
        size_t len = strlen(name);
        if (len > 1 && (*name == '"' || *name == '\'') && name[len - 1] == *name) { name[len - 1] = 0; name++; }
        Face *best = NULL;
        int asked = *weight ? *weight : 400;
        for (guint k = 0; k < faces->len; k++) {
            Face *f = g_ptr_array_index(faces, k);
            if (g_ascii_strcasecmp(f->name, name)) continue;
            if (!best || distance(f, asked, *italic) < distance(best, asked, *italic)) best = f;
        }
        if (!best) continue;
        if (!any && i == 0) {
            if (!best->any_weight) *weight = best->own_weight;
            /* One that is not there is made of the upright one, as elsewhere. */
            if (best->italic == *italic) *italic = best->own_italic;
        }
        any = TRUE;
        g_free(names[i]);
        names[i] = g_strdup(best->family);
    }
    char *all = any ? g_strjoinv(",", names) : NULL;
    g_strfreev(names);
    return all;
}

/* ---- pictures of views ---- */

typedef struct { uint64_t id, born; float scale; } Shot;
static GArray *shots;
static GdkFrameClock *clock_of_shots;

static void answer(uint64_t id, gboolean ok, const char *text) { bn_push((BnEvent){.kind = BN_EV_SNAPSHOT, .id = id, .a = ok, .text = text}); }

static void shoot(BnView *v, float asked) {
    GtkWidget *w = GTK_WIDGET(v);
    float scale = asked > 0 ? asked : (float)gdk_surface_get_scale(gtk_native_get_surface(GTK_NATIVE(bn_window)));
    double width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
    if (width < 1 || height < 1) { answer(v->id, FALSE, "it has no size"); return; }
    if (width * scale > 16384 || height * scale > 16384) { answer(v->id, FALSE, "the picture would have more than 16384 pixels on a side"); return; }
    GtkSnapshot *s = gtk_snapshot_new();
    gtk_snapshot_scale(s, scale, scale);
    GdkPaintable *shown = gtk_widget_paintable_new(w);
    gdk_paintable_snapshot(shown, s, width, height);
    GskRenderNode *node = gtk_snapshot_free_to_node(s);
    g_object_unref(shown);
    graphene_rect_t all = GRAPHENE_RECT_INIT(0, 0, ceilf((float)width * scale), ceilf((float)height * scale));
    /* Without anything in it a view has no node, and is a clear picture. */
    if (!node) node = gsk_color_node_new(&(GdkRGBA){0, 0, 0, 0}, &all);
    GdkTexture *t = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(bn_window)), node, &all);
    gsk_render_node_unref(node);
    GBytes *png = gdk_texture_save_to_png_bytes(t);
    g_object_unref(t);
    gsize len;
    const guchar *raw = g_bytes_get_data(png, &len);
    char *text = g_base64_encode(raw, len), *url = g_strconcat("data:image/png;base64,", text, NULL);
    answer(v->id, TRUE, url);
    g_free(text);
    g_free(url);
    g_bytes_unref(png);
}

static void on_shown(GdkFrameClock *clock, gpointer data) {
    (void)data;
    g_signal_handlers_disconnect_by_func(clock, on_shown, NULL);
    g_clear_object(&clock_of_shots);
    GArray *now = shots;
    shots = NULL;
    for (guint i = 0; now && i < now->len; i++) {
        Shot *s = &g_array_index(now, Shot, i);
        BnView *v = bn_find(s->id);
        if (v && v->born == s->born) shoot(v, s->scale);
    }
    if (now) g_array_unref(now);
}

/* What changes with the buffer at hand is laid out for the next frame, so the picture is made behind that. */
void bn_snapshot(BnView *v, float scale) {
    GdkFrameClock *clock = gtk_widget_get_mapped(GTK_WIDGET(v)) ? gtk_widget_get_frame_clock(bn_window) : NULL;
    if (!clock) { answer(v->id, FALSE, "the window does not show"); return; }
    if (!shots) shots = g_array_new(FALSE, FALSE, sizeof(Shot));
    Shot s = {v->id, v->born, scale};
    g_array_append_val(shots, s);
    gtk_widget_queue_draw(GTK_WIDGET(v));
    if (clock_of_shots) return;
    clock_of_shots = g_object_ref(clock);
    g_signal_connect(clock, "after-paint", G_CALLBACK(on_shown), NULL);
}

void bn_keep_end(void) {
    if (clock_of_shots) g_signal_handlers_disconnect_by_func(clock_of_shots, on_shown, NULL);
    g_clear_object(&clock_of_shots);
    g_clear_pointer(&shots, g_array_unref);
    g_clear_pointer(&kept, g_hash_table_unref);
    g_clear_pointer(&why_not, g_free);
}
