/* Ported from nsh crates/nsh-platform-windows/src/text.rs (Apache-2.0, Copyright 2026 Longbridge),
 * changed.
 *
 * Text for the Win32 host. One DirectWrite layout measures and draws a paragraph; where its lines
 * lie, how it is cut short and which colors it has is worked out here. */
#include "win32_host.h"
#include <math.h>

/* From dwrite.h and dwrite_2.h, which C cannot read. */
STDAPI DWriteCreateFactory(UINT32 type, REFIID riid, IUnknown **factory);
static const GUID IID_DwriteFactory2 = {0x0439fc60, 0xca44, 0x4994, {0x8d, 0xee, 0x3a, 0x9a, 0xf7, 0xb7, 0x32, 0xec}};
static const GUID IID_DwriteLayout1 = {0x9064d822, 0x80a7, 0x465c, {0xa9, 0x86, 0xdf, 0x65, 0xf7, 0x8b, 0x8f, 0xeb}};
static const GUID IID_DwritePixelSnapping = {0xeaf3a2da, 0xecf4, 0x4d24, {0xb6, 0x44, 0xb3, 0x4f, 0x68, 0x42, 0x02, 0x4b}};
static const GUID IID_DwriteTextRenderer = {0xef8a8135, 0x5cc6, 0x45fe, {0x88, 0x25, 0xc5, 0xa0, 0x72, 0x4e, 0xb8, 0x19}};

static BnDwrite *dwrite;
static BnFonts *fonts;
static WCHAR ui_family[LF_FACESIZE];
static float ui_size;
static WCHAR locale[LOCALE_NAME_MAX_LENGTH], app_language[LOCALE_NAME_MAX_LENGTH];
static UINT32 epoch = 1; /* counts changes of the system's font */

/* ---- fonts ---- */

static BOOL has_family(const WCHAR *name) {
    UINT32 at;
    BOOL there = FALSE;
    return fonts && SUCCEEDED(fonts->v->FindFamilyName(fonts, name, &at, &there)) && there;
}

void bn_text_language(BnStr tag) {
    int n = tag.len < LOCALE_NAME_MAX_LENGTH ? MultiByteToWideChar(CP_UTF8, 0, tag.p, (int)tag.len, app_language, LOCALE_NAME_MAX_LENGTH - 1) : 0;
    app_language[n] = 0;
}

BOOL bn_text_settings(BOOL installed) {
    NONCLIENTMETRICSW m;
    WCHAR family[LF_FACESIZE], old_locale[LOCALE_NAME_MAX_LENGTH];
    float size = ui_size;
    wcscpy(family, ui_family);
    wcscpy(old_locale, locale);
    if (installed && dwrite) {
        BN_FREE(fonts);
        if (FAILED(dwrite->v->GetSystemFontCollection(dwrite, &fonts, TRUE))) fonts = NULL;
    }
    memset(&m, 0, sizeof m);
    m.cbSize = sizeof m;
    ui_size = 12;
    wcscpy(ui_family, L"Segoe UI");
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, 96)) {
        LONG h = m.lfMessageFont.lfHeight;
        if (h) ui_size = (float)(h < 0 ? -h : h);
        if (has_family(m.lfMessageFont.lfFaceName)) wcscpy(ui_family, m.lfMessageFont.lfFaceName);
    }
    static const WCHAR *const others[] = {L"Segoe UI", L"Tahoma", L"Arial"};
    for (int i = 0; i < 3 && !has_family(ui_family); i++) wcscpy(ui_family, others[i]);
    if (!GetUserDefaultLocaleName(locale, ARRAYSIZE(locale))) wcscpy(locale, L"en-us");
    /* The user's own says more of the same language: "de-AT" for an app in "de". */
    size_t same = wcslen(app_language);
    if (same && (_wcsnicmp(locale, app_language, same) != 0 || (locale[same] && locale[same] != L'-'))) wcscpy(locale, app_language);
    BOOL other = installed || size != ui_size || wcscmp(family, ui_family) != 0 || wcscmp(old_locale, locale) != 0;
    if (other) epoch++;
    return other;
}

BOOL bn_text_start(void) {
    if (dwrite) return TRUE;
    if (FAILED(DWriteCreateFactory(0, &IID_DwriteFactory2, (IUnknown **)&dwrite))) return FALSE;
    if (FAILED(dwrite->v->GetSystemFontCollection(dwrite, &fonts, FALSE))) fonts = NULL;
    bn_text_settings(FALSE);
    return TRUE;
}

/* Names that CSS or other systems use. */
static const WCHAR *known_name(const WCHAR *name) {
    static const struct { const WCHAR *from, *to; } names[] = {
        {L"monospace", L"Consolas"}, {L"ui-monospace", L"Consolas"}, {L"Menlo", L"Consolas"}, {L"Monaco", L"Consolas"},
        {L"SF Mono", L"Consolas"}, {L"Courier", L"Consolas"}, {L"serif", L"Times New Roman"}, {L"ui-serif", L"Times New Roman"},
        {L"Times", L"Times New Roman"}, {L"New York", L"Times New Roman"}, {L"cursive", L"Comic Sans MS"}, {L"fantasy", L"Impact"},
        {L"Helvetica", L"Arial"}, {L"Helvetica Neue", L"Arial"}, {L"sans-serif", NULL}, {L"system-ui", NULL}, {L"ui-sans-serif", NULL}};
    for (size_t i = 0; i < ARRAYSIZE(names); i++) if (_wcsicmp(name, names[i].from) == 0) return names[i].to ? names[i].to : ui_family;
    return name;
}

/* Families that texts fall back to, by a number from 1 on. */
static struct { WCHAR name[LF_FACESIZE]; BnOneFont *font; UINT32 epoch; } fallbacks[256];
static int n_fallbacks = 1;

static uint8_t fallback_number(const WCHAR *name) {
    for (int i = 1; i < n_fallbacks; i++) if (_wcsicmp(fallbacks[i].name, name) == 0) return (uint8_t)i;
    if (n_fallbacks == (int)ARRAYSIZE(fallbacks)) return 0;
    wcscpy(fallbacks[n_fallbacks].name, name);
    return (uint8_t)n_fallbacks++;
}

static BnOneFont *font_of(const WCHAR *family) {
    UINT32 at;
    BOOL there = FALSE;
    BnFamily *f = NULL;
    BnOneFont *font = NULL;
    if (!fonts || FAILED(fonts->v->FindFamilyName(fonts, family, &at, &there)) || !there || FAILED(fonts->v->GetFontFamily(fonts, at, &f))) return NULL;
    if (FAILED(f->v->GetFirstMatchingFont(f, 400, 5, 0, &font))) font = NULL;
    BN_FREE(f);
    return font;
}

/* Whether the family with a number has a letter. */
static BOOL can_write(int number, UINT32 letter) {
    BOOL has = FALSE;
    if (fallbacks[number].epoch != epoch) {
        BN_FREE(fallbacks[number].font);
        fallbacks[number].font = font_of(fallbacks[number].name);
        fallbacks[number].epoch = epoch;
    }
    BnOneFont *f = fallbacks[number].font;
    return f && SUCCEEDED(f->v->HasCharacter(f, letter, &has)) && has;
}

/* The first family of a comma-separated list that this computer has, and those after it. */
static void pick_family(BnStr list, WCHAR out[LF_FACESIZE], uint8_t others[3]) {
    static struct { char *list; UINT32 epoch; WCHAR family[LF_FACESIZE]; uint8_t others[3]; } seen[16];
    static int next;
    int n_others = -1; /* none yet, not even the first */
    wcscpy(out, ui_family);
    memset(others, 0, 3);
    if (!list.len) return;
    for (int i = 0; i < (int)ARRAYSIZE(seen); i++) {
        if (seen[i].list && seen[i].epoch == epoch && strlen(seen[i].list) == list.len && memcmp(seen[i].list, list.p, list.len) == 0) {
            wcscpy(out, seen[i].family);
            memcpy(others, seen[i].others, 3);
            return;
        }
    }
    WCHAR *all = bn_wide(list.p, list.len);
    for (WCHAR *name = all, *end; name; name = end) {
        end = wcschr(name, L',');
        if (end) *end++ = 0;
        while (*name == L' ' || *name == L'"' || *name == L'\'') name++;
        size_t n = wcslen(name);
        while (n && (name[n - 1] == L' ' || name[n - 1] == L'"' || name[n - 1] == L'\'')) name[--n] = 0;
        const WCHAR *real = known_name(name);
        if (!has_family(real) && wcscmp(real, L"Consolas") == 0) real = L"Courier New";
        if (wcslen(real) < LF_FACESIZE && has_family(real)) {
            if (n_others < 0) wcscpy(out, real);
            else others[n_others] = fallback_number(real);
            if (++n_others == 3) break;
        }
    }
    free(all);
    free(seen[next].list);
    seen[next].list = bn_alloc(list.len + 1);
    memcpy(seen[next].list, list.p, list.len);
    seen[next].epoch = epoch;
    wcscpy(seen[next].family, out);
    memcpy(seen[next].others, others, 3);
    next = (next + 1) % (int)ARRAYSIZE(seen);
}

BnFontInfo bn_font_info(const BnTextStyle *t) {
    static struct { BnFontInfo f; UINT32 epoch; } seen[32];
    static int next;
    BnFontInfo f;
    memset(&f, 0, sizeof f);
    pick_family(t->family, f.family, f.others);
    f.size = t->size > 0 ? t->size : ui_size;
    f.weight = t->weight ? min(max(t->weight, 1), 999) : 400;
    f.italic = t->italic != 0;
    int hit = -1;
    for (int i = 0; i < (int)ARRAYSIZE(seen) && hit < 0; i++) {
        if (seen[i].epoch == epoch && seen[i].f.weight == f.weight && seen[i].f.italic == f.italic && wcscmp(seen[i].f.family, f.family) == 0) hit = i;
    }
    if (hit < 0) {
        BnFontInfo unit = f;
        UINT32 at;
        BOOL there = FALSE;
        BnFamily *family = NULL;
        BnOneFont *font = NULL;
        unit.ascent = 0.9f;
        unit.descent = 0.25f;
        if (fonts && SUCCEEDED(fonts->v->FindFamilyName(fonts, f.family, &at, &there)) && there && SUCCEEDED(fonts->v->GetFontFamily(fonts, at, &family)) &&
            SUCCEEDED(family->v->GetFirstMatchingFont(family, f.weight, 5, f.italic ? 2 : 0, &font))) {
            BnFontMetrics m;
            font->v->GetMetrics(font, &m);
            if (m.units) {
                unit.ascent = (float)m.ascent / m.units;
                unit.descent = (float)m.descent / m.units;
            }
        }
        BN_FREE(font);
        BN_FREE(family);
        hit = next;
        next = (next + 1) % (int)ARRAYSIZE(seen);
        seen[hit].f = unit;
        seen[hit].epoch = epoch;
    }
    f.ascent = seen[hit].f.ascent * f.size;
    f.descent = seen[hit].f.descent * f.size;
    f.line = t->line_height > 0 ? t->line_height : f.ascent + f.descent;
    return f;
}

/* ---- paragraphs ---- */

typedef struct {
    UINT32 from, to;
    BnFontInfo font;
    float spacing;
    uint32_t color, bg;
    uint8_t decoration;
    char *link; /* or NULL */
} Span;

/* Splits a layout into runs of one style each, and says which style that is. */
typedef struct { const IUnknownVtbl *v; int span; } Mark;

typedef struct { UINT32 from, len; float top, baseline, height, width; UINT32 cell; /* its first one */ } Line;

/* One or more shown characters that are drawn as one, and the space they take on their line. */
typedef struct { UINT32 at, len, line; float left, width; BOOL back; /* read from right to left */ } Cell;

struct BnPara {
    WCHAR *text;
    UINT32 len;
    Span *spans;
    Mark *marks;
    int n_spans;
    uint8_t align;
    UINT32 max_lines;
    BOOL selectable, wrap;
    BOOL linked, colored; /* some span has a link, or a color behind it */
    UINT32 sel_from, sel_to;

    /* Laid out for one width. What is shown can be shorter than the text; `source` says where in
     * the text each shown character is from. */
    BnLayout *layout;
    float width;
    UINT32 epoch;
    WCHAR *shown;
    UINT32 *source, shown_len;
    Line *lines;
    UINT32 n_lines;
    float w, h;
    Cell *cells; /* found when they are needed */
    UINT32 n_cells, room;
};

/* The layout gets lines of this height, so that a position in it tells the number of the line. */
#define PITCH 256.0f

static HRESULT BN_CALL mark_query(IUnknown *me, REFIID id, void **out) {
    *out = IsEqualIID(id, &IID_IUnknown) ? me : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG BN_CALL mark_count(IUnknown *me) { (void)me; return 1; }
static const IUnknownVtbl mark_vtbl = {mark_query, mark_count, mark_count};

static void change_case(WCHAR *s, UINT32 n, uint8_t how, WCHAR before) {
    if (!how || !n) return;
    WCHAR *copy = bn_alloc((size_t)n * sizeof *copy);
    memcpy(copy, s, (size_t)n * sizeof *copy);
    if (LCMapStringEx(LOCALE_NAME_USER_DEFAULT, (how == 2 ? LCMAP_LOWERCASE : LCMAP_UPPERCASE) | LCMAP_LINGUISTIC_CASING, copy, (int)n, s, (int)n, NULL, NULL, 0) != (int)n) memcpy(s, copy, (size_t)n * sizeof *copy);
    if (how == 3) {
        /* Only the first letter of a word. */
        for (UINT32 i = 0; i < n; i++) {
            WCHAR last = i ? copy[i - 1] : before;
            if (IsCharAlphaNumericW(last) || last == L'\'' || last == 0x2019) s[i] = copy[i];
        }
    }
    free(copy);
}

BnPara *bn_para(BnIn *in) {
    BnText t = bn_text(in);
    BnPara *p = bn_alloc(sizeof *p);
    p->align = t.align;
    p->max_lines = t.lines;
    p->selectable = t.selectable;
    p->wrap = t.wrap;
    uint32_t room = min(t.spans, (uint32_t)(in->end - in->p) / 8 + 1);
    p->spans = bn_alloc((room + 1) * sizeof *p->spans);
    p->marks = bn_alloc((room + 1) * sizeof *p->marks);
    p->text = bn_alloc(sizeof *p->text);
    for (uint32_t i = 0; i < room && !in->bad; i++) {
        BnSpan s = bn_span(in);
        if (in->bad) break;
        WCHAR *w = bn_wide(s.text.p, s.text.len);
        UINT32 n = (UINT32)wcslen(w);
        p->text = realloc(p->text, (size_t)(p->len + n + 1) * sizeof *p->text);
        if (!p->text) abort();
        memcpy(p->text + p->len, w, ((size_t)n + 1) * sizeof *w);
        free(w);
        change_case(p->text + p->len, n, s.style.text_case, p->len ? p->text[p->len - 1] : L' ');
        Span *to = &p->spans[p->n_spans];
        to->from = p->len;
        to->to = p->len += n;
        to->font = bn_font_info(&s.style);
        to->spacing = s.style.spacing;
        to->color = s.style.color;
        to->bg = s.style.bg;
        to->decoration = s.style.decoration;
        if (s.link.len) {
            to->link = bn_alloc((size_t)s.link.len + 1);
            memcpy(to->link, s.link.p, s.link.len);
            p->linked = TRUE;
        }
        p->colored |= (s.style.bg & 0xff) != 0;
        p->n_spans++;
    }
    if (!p->n_spans) {
        BnTextStyle plain;
        memset(&plain, 0, sizeof plain);
        plain.family.p = "";
        p->spans[0].font = bn_font_info(&plain);
        p->n_spans = 1;
    }
    for (int i = 0; i < p->n_spans; i++) { p->marks[i].v = &mark_vtbl; p->marks[i].span = i; }
    return p;
}

static void drop_layout(BnPara *p) {
    BN_FREE(p->layout);
    free(p->shown);
    free(p->source);
    free(p->lines);
    free(p->cells);
    p->shown = NULL;
    p->source = NULL;
    p->lines = NULL;
    p->cells = NULL;
    p->n_lines = p->shown_len = p->n_cells = p->room = 0;
}

void bn_para_free(BnPara *p) {
    if (!p) return;
    drop_layout(p);
    for (int i = 0; i < p->n_spans; i++) free(p->spans[i].link);
    free(p->text);
    free(p->spans);
    free(p->marks);
    free(p);
}

/* The first span that goes on after `at`, or the last one. */
static int span_at(const BnPara *p, UINT32 at) {
    int from = 0, to = p->n_spans - 1;
    while (from < to) {
        int mid = (from + to) / 2;
        if (at < p->spans[mid].to) to = mid; else from = mid + 1;
    }
    return from;
}

/* Whether the first letter with a direction runs from right to left. Without one it goes as the
 * system's language does. */
BOOL bn_runs_left(const WCHAR *s, int n) {
    for (int i = 0; i < n; i++) {
        WORD type = 0;
        if (!GetStringTypeW(CT_CTYPE2, s + i, 1, &type)) continue;
        if (type == C2_LEFTTORIGHT) return FALSE;
        if (type == C2_RIGHTTOLEFT) return TRUE;
    }
    return bn_host.rtl;
}

/* Where part number `n` of a very long text begins: behind a space, if there is one close by. */
enum { PART = 16384 };
static UINT32 part_from(const WCHAR *text, UINT32 len, UINT32 n) {
    UINT32 at = n * PART;
    if (!n || at >= len) return min(at, len);
    for (UINT32 i = at; i > at - 100; i--) if (text[i - 1] == L' ' || text[i - 1] == L'\n') return i;
    return IS_LOW_SURROGATE(text[at]) ? at - 1 : at;
}

/* The places of letters in a run are counted in 16 bits, and Wine never comes to an end with a longer
 * one. A size that is off by the smallest step there is begins another run. */
static void split(BnLayout *l, const WCHAR *text, UINT32 len, float size, UINT32 from, UINT32 to) {
    if (len <= PART) return;
    for (UINT32 n = from / PART; n * PART < to + 100; n++) {
        BnRange r = {max(part_from(text, len, n), from), 0};
        UINT32 end = min(part_from(text, len, n + 1), to);
        if (n % 2 == 0 || end <= r.from) continue;
        r.len = end - r.from;
        l->v->SetFontSize(l, nextafterf(size, 0), r);
    }
}

/* Gives letters that the font does not have to the next one of the app's list that has them. What none
 * of them has goes to one that Windows chooses. */
static void fall_back(BnLayout *l, const WCHAR *text, const BnFontInfo *f, UINT32 from, UINT32 to) {
    if (!f->others[0]) return;
    int own = 0, now = 0;
    UINT32 begun = from;
    for (UINT32 at = from; at <= to;) {
        int number = 0;
        UINT32 letter = 0, n = 1;
        if (at < to) {
            letter = text[at];
            if (at + 1 < to && IS_SURROGATE_PAIR(text[at], text[at + 1])) { letter = 0x10000 + ((letter - 0xd800) << 10) + (text[at + 1] - 0xdc00u); n = 2; }
            /* Every font has these. What belongs to the letter before stays with it. */
            BOOL plain = letter < 0x7f, part = letter == 0x200d || (letter >= 0xfe00 && letter <= 0xfe0f) || (letter >= 0x300 && letter < 0x370);
            if (part) { at += n; continue; }
            if (!plain) {
                if (!own) own = fallback_number(f->family);
                if (own && !can_write(own, letter)) for (int i = 0; i < 3 && f->others[i] && !number; i++) if (can_write(f->others[i], letter)) number = f->others[i];
            }
        }
        if (number != now || at == to) {
            BnRange r = {begun, at - begun};
            if (now && r.len) l->v->SetFontFamilyName(l, fallbacks[now].name, r);
            now = number;
            begun = at;
        }
        at += n;
    }
}

static BnLayout *new_layout(const WCHAR *text, UINT32 len, const BnFontInfo *f, float width) {
    BnFormat *format = NULL;
    BnLayout *base = NULL, *l = NULL;
    if (!dwrite || FAILED(dwrite->v->CreateTextFormat(dwrite, f->family, NULL, f->weight, f->italic ? 2 : 0, 5, f->size, locale, &format))) return NULL;
    if (SUCCEEDED(dwrite->v->CreateTextLayout(dwrite, text, len, format, width, 1e7f, &base))) {
        if (FAILED(base->v->QueryInterface(base, &IID_DwriteLayout1, (void **)&l))) l = NULL;
        base->v->Release(base);
    }
    if (l) { split(l, text, len, f->size, 0, len); fall_back(l, text, f, 0, len); }
    format->v->Release(format);
    return l;
}

/* Lays out what `shown` holds. */
static BnLayout *lay(BnPara *p, float width) {
    const Span *first = &p->spans[span_at(p, p->shown_len ? p->source[0] : 0)];
    BnLayout *l = new_layout(p->shown, p->shown_len, &first->font, width);
    if (!l) return NULL;
    static const UINT32 aligns[] = {BN_TEXT_LEADING, BN_TEXT_CENTER, BN_TEXT_TRAILING, BN_TEXT_JUSTIFIED};
    l->v->SetWordWrapping(l, p->wrap ? BN_WRAP_EMERGENCY : BN_WRAP_NO);
    l->v->SetReadingDirection(l, bn_runs_left(p->text, (int)p->len) ? BN_READ_RTL : BN_READ_LTR);
    l->v->SetTextAlignment(l, aligns[p->align & 3]);
    l->v->SetLineSpacing(l, BN_SPACING_UNIFORM, PITCH, PITCH / 2);
    for (UINT32 from = 0, to; from < p->shown_len; from = to) {
        int i = span_at(p, p->source[from]);
        for (to = from + 1; to < p->shown_len && span_at(p, p->source[to]) == i;) to++;
        const Span *s = &p->spans[i];
        BnRange r = {from, to - from};
        if (s != first) {
            l->v->SetFontFamilyName(l, s->font.family, r);
            l->v->SetFontSize(l, s->font.size, r);
            split(l, p->shown, p->shown_len, s->font.size, from, to);
            fall_back(l, p->shown, &s->font, from, to);
            l->v->SetFontWeight(l, s->font.weight, r);
            l->v->SetFontStyle(l, s->font.italic ? 2 : 0, r);
        }
        if (s->spacing != 0) l->v->SetCharacterSpacing(l, 0, s->spacing, 0, r);
        if (s->decoration & 1) l->v->SetUnderline(l, TRUE, r);
        if (s->decoration & 2) l->v->SetStrikethrough(l, TRUE, r);
        l->v->SetDrawingEffect(l, (IUnknown *)&p->marks[i], r);
    }
    return l;
}

/* Where the lines begin and how long and wide they are. */
static void find_lines(BnPara *p) {
    UINT32 n = 0, c = 0;
    p->layout->v->GetLineMetrics(p->layout, NULL, 0, &n);
    p->layout->v->GetClusterMetrics(p->layout, NULL, 0, &c);
    BnTextLine *m = bn_alloc((size_t)(n + 1) * sizeof *m);
    BnCluster *k = bn_alloc((size_t)(c + 1) * sizeof *k);
    if (FAILED(p->layout->v->GetLineMetrics(p->layout, m, n, &n))) n = 0;
    if (FAILED(p->layout->v->GetClusterMetrics(p->layout, k, c, &c))) c = 0;
    free(p->lines);
    p->lines = bn_alloc((size_t)(n + 1) * sizeof *p->lines);
    p->n_lines = n;
    UINT32 at = 0, ci = 0;
    for (UINT32 i = 0; i < n; i++) {
        Line *l = &p->lines[i];
        l->from = at;
        l->len = m[i].len;
        at += m[i].len;
        /* Spaces at the end count, except where the line was broken at them. */
        BOOL ends = m[i].newline > 0 || i + 1 == n;
        float sum = 0;
        for (UINT32 done = l->from; ci < c && done < at; done += k[ci++].len) {
            if (k[ci].flags & BN_CLUSTER_NEWLINE) continue;
            sum += k[ci].width;
            if (ends || !(k[ci].flags & BN_CLUSTER_SPACE)) l->width = sum;
        }
    }
    free(m);
    free(k);
}

/* The width of "..." in the style of `span`. */
static float dots_width(const Span *s) {
    BnLayout *l = new_layout(L"\x2026", 1, &s->font, 1e6f);
    BnTextSize size;
    float w = s->font.size;
    if (l && SUCCEEDED(l->v->GetMetrics(l, &size))) w = size.width_all + s->spacing;
    BN_FREE(l);
    return w;
}

/* Goes through the characters of a layout once, however many lines have to be cut. */
typedef struct { BnCluster *k; UINT32 n, i, at; int span; float dots; } Cutter;

static Cutter cutter_of(const BnPara *p) {
    Cutter c = {NULL, 0, 0, 0, -1, 0};
    p->layout->v->GetClusterMetrics(p->layout, NULL, 0, &c.n);
    c.k = bn_alloc((size_t)(c.n + 1) * sizeof *c.k);
    if (FAILED(p->layout->v->GetClusterMetrics(p->layout, c.k, c.n, &c.n))) c.n = 0;
    return c;
}

/* How many of the characters of a line fit into `width` with "..." after them. */
static UINT32 fitting(const BnPara *p, Cutter *c, const Line *l, float width) {
    UINT32 to = l->from + l->len, best = l->from;
    float sum = 0;
    for (; c->i < c->n && c->at < to; c->at += c->k[c->i++].len) {
        const BnCluster *k = &c->k[c->i];
        if (c->at < l->from || k->flags & BN_CLUSTER_NEWLINE) continue;
        int s = span_at(p, p->source[c->at]);
        if (s != c->span) { c->span = s; c->dots = dots_width(&p->spans[s]); }
        sum += k->width;
        if (sum + c->dots > width + 0.01f) break;
        if (!(k->flags & BN_CLUSTER_SPACE)) best = c->at + k->len;
    }
    return best - l->from;
}

/* Shows the text as whole. */
static void show_all(BnPara *p) {
    free(p->shown);
    free(p->source);
    p->shown = bn_alloc((size_t)(p->len + 1) * sizeof *p->shown);
    p->source = bn_alloc((size_t)(p->len + 1) * sizeof *p->source);
    for (UINT32 i = 0; i < p->len; i++) { p->shown[i] = p->text[i]; p->source[i] = i; }
    p->shown_len = p->len;
}

/* Appends to what is shown of the text. */
static void show_more(BnPara *p, WCHAR c, UINT32 source) {
    p->shown[p->shown_len] = c;
    p->source[p->shown_len++] = source;
}

/* Cuts lines that are too long, or the text after its last line, and puts "..." there. */
static void shorten(BnPara *p, float width) {
    const Line *l = p->lines;
    UINT32 n = p->shown_len, lines = p->max_lines ? min(p->n_lines, p->max_lines) : p->n_lines, cuts = 0;
    if (width <= 0) return;
    /* What is cut, and how much of it stays. */
    BOOL *here = bn_alloc((size_t)(lines + 1) * sizeof *here);
    UINT32 *kept = bn_alloc((size_t)(lines + 1) * sizeof *kept);
    for (UINT32 i = 0; i < lines; i++) {
        here[i] = (i + 1 == lines && lines < p->n_lines) || (!p->wrap && l[i].width > width + 0.01f);
        cuts += here[i] != 0;
    }
    if (cuts) {
        Cutter c = cutter_of(p);
        for (UINT32 i = 0; i < lines; i++) if (here[i]) kept[i] = fitting(p, &c, &l[i], width);
        free(c.k);
    }
    /* If the shortened last line fits onto the one before, it has to be kept from moving there. */
    for (int hold = 0; cuts && hold < (p->wrap ? 2 : 1); hold++) {
        WCHAR *old = p->shown;
        UINT32 *source = p->source;
        p->shown = bn_alloc(((size_t)n + 2 * (size_t)lines + 2) * sizeof *p->shown);
        p->source = bn_alloc(((size_t)n + 2 * (size_t)lines + 2) * sizeof *p->source);
        p->shown_len = 0;
        const WCHAR *from = hold ? p->text : old;
        for (UINT32 i = 0; i < lines; i++) {
            if (hold && here[i] && i && from[l[i].from - 1] != L'\n') show_more(p, L'\n', l[i].from - 1);
            UINT32 end = l[i].from + (here[i] ? kept[i] : l[i].len);
            for (UINT32 k = l[i].from; k < end; k++) show_more(p, from[k], k);
            if (!here[i]) continue;
            show_more(p, 0x2026, end > l[i].from ? end - 1 : l[i].from);
            if (!p->wrap && i + 1 < lines) show_more(p, L'\n', l[i].from + l[i].len - 1);
        }
        free(old);
        free(source);
        BN_FREE(p->layout);
        p->layout = lay(p, width);
        UINT32 now = 0;
        if (p->layout) p->layout->v->GetLineMetrics(p->layout, NULL, 0, &now);
        if (!p->layout || !p->wrap || now >= lines) break;
    }
    free(here);
    free(kept);
    if (cuts && p->layout) find_lines(p);
}

/* Puts the lines below each other. The box of a line holds the boxes of all its runs. */
static void place_lines(BnPara *p) {
    float y = 0;
    p->w = 0;
    for (UINT32 i = 0; i < p->n_lines; i++) {
        Line *l = &p->lines[i];
        float up = 0, down = 0;
        int from = span_at(p, l->from < p->shown_len ? p->source[l->from] : p->len), to = l->len && l->from + l->len <= p->shown_len ? span_at(p, p->source[l->from + l->len - 1]) : from;
        for (int s = from; s <= to; s++) {
            const BnFontInfo *f = &p->spans[s].font;
            if (s != from && p->spans[s].from == p->spans[s].to) continue;
            float lead = (f->line - f->ascent - f->descent) / 2;
            up = s == from ? f->ascent + lead : max(up, f->ascent + lead);
            down = s == from ? f->descent + lead : max(down, f->descent + lead);
        }
        l->top = y;
        l->baseline = y + up;
        l->height = up + down;
        y += l->height;
        p->w = max(p->w, l->width);
    }
    p->h = y;
}

static BOOL lay_out(BnPara *p, float width) {
    width = min(max(width, 0), 1e6f);
    if (p->layout && p->width == width && p->epoch == epoch) return TRUE;
    drop_layout(p);
    show_all(p);
    p->width = width;
    p->epoch = epoch;
    p->layout = lay(p, width);
    if (!p->layout) return FALSE;
    find_lines(p);
    if (!p->wrap || p->max_lines) shorten(p, width);
    if (!p->layout) return FALSE;
    place_lines(p);
    return TRUE;
}

void bn_para_measure(BnPara *p, float width, double *w, double *h, double *baseline) {
    if (!lay_out(p, width)) return;
    *w = ceil(p->w - 0.001);
    *h = ceil(p->h - 0.001);
    *baseline = p->n_lines ? p->lines[0].baseline : 0;
}

const WCHAR *bn_para_text(const BnPara *p) { return p->text; }
BOOL bn_para_selectable(const BnPara *p) { return p->selectable; }

/* ---- drawing ---- */

/* Gets the glyphs of a layout and draws them, or collects their outlines. */
typedef struct {
    BnDrawer base;
    const BnPara *para; /* NULL: a single style, given by the rest */
    float x, y, top, bottom;
    uint32_t ink;
    BnBrush *brush;
    BnSink *outline;
} Drawer;

static HRESULT BN_CALL drawer_query(BnDrawer *me, REFIID id, void **out) {
    BOOL ok = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_DwritePixelSnapping) || IsEqualIID(id, &IID_DwriteTextRenderer);
    *out = ok ? me : NULL;
    return ok ? S_OK : E_NOINTERFACE;
}
static ULONG BN_CALL drawer_count(BnDrawer *me) { (void)me; return 1; }
static HRESULT BN_CALL no_snapping(BnDrawer *me, void *cx, BOOL *out) {
    (void)me; (void)cx;
    *out = TRUE; /* lines move after the layout is done, so only the host can round their place */
    return S_OK;
}
static HRESULT BN_CALL drawer_transform(BnDrawer *me, void *cx, BnMatrix *out) {
    (void)me; (void)cx;
    *out = bn_gfx.world;
    return S_OK;
}
static HRESULT BN_CALL drawer_scale(BnDrawer *me, void *cx, float *out) {
    (void)me; (void)cx;
    *out = bn_gfx.scale > 0 ? bn_gfx.scale : 1;
    return S_OK;
}

/* Puts a height onto a whole pixel, unless the text is turned. */
static float snap_y(float y) {
    BnMatrix m = bn_gfx.world;
    float s = bn_gfx.scale * m.d;
    if (m.b != 0 || m.c != 0 || s <= 0) return y;
    float off = m.f * bn_gfx.scale;
    return (roundf(y * s + off) - off) / s;
}

/* Finds the place of the line that a height in the layout belongs to. */
static BOOL real_line(const Drawer *d, float *y) {
    if (!d->para) { *y += d->y; return TRUE; }
    UINT32 i = (UINT32)max(*y / PITCH, 0);
    if (i >= d->para->n_lines) return FALSE;
    const Line *l = &d->para->lines[i];
    if (d->y + l->top + l->height * 2 < d->top || d->y + l->top - l->height > d->bottom) return FALSE;
    *y = d->y + l->baseline;
    return TRUE;
}

static BnBrush *ink_of(const Drawer *d, IUnknown *mark) {
    if (d->brush) return d->brush;
    uint32_t c = d->para && mark ? d->para->spans[((Mark *)mark)->span].color : 0;
    return bn_solid(c ? c : d->ink);
}

/* A sink that moves what it gets, so that the outlines of many glyphs fit into one shape. */
typedef struct { BnSink base; BnSink *to; float x, y; } Mover;
static HRESULT BN_CALL mover_query(BnSink *me, REFIID id, void **out) { (void)id; *out = me; return S_OK; }
static ULONG BN_CALL mover_count(BnSink *me) { (void)me; return 1; }
static void BN_CALL mover_mode(BnSink *me, UINT32 mode) { (void)me; (void)mode; }
static BnPoint moved(const Mover *m, BnPoint p) { p.x += m->x; p.y += m->y; return p; }
static void BN_CALL mover_begin(BnSink *me, BnPoint p, UINT32 hollow) { Mover *m = (Mover *)me; m->to->v->BeginFigure(m->to, moved(m, p), hollow); }
static void BN_CALL mover_lines(BnSink *me, const BnPoint *p, UINT32 n) {
    Mover *m = (Mover *)me;
    for (UINT32 i = 0; i < n; i++) m->to->v->AddLine(m->to, moved(m, p[i]));
}
static void BN_CALL mover_beziers(BnSink *me, const BnBezier *b, UINT32 n) {
    Mover *m = (Mover *)me;
    for (UINT32 i = 0; i < n; i++) {
        BnBezier c = {moved(m, b[i].c1), moved(m, b[i].c2), moved(m, b[i].to)};
        m->to->v->AddBezier(m->to, &c);
    }
}
static void BN_CALL mover_end(BnSink *me, UINT32 closed) { Mover *m = (Mover *)me; m->to->v->EndFigure(m->to, closed); }
static HRESULT BN_CALL mover_close(BnSink *me) { (void)me; return S_OK; }

static HRESULT outline_of(const BnGlyphs *run, BnSink *to, float x, float y) {
    static const BnSinkVtbl v = {.QueryInterface = mover_query, .AddRef = mover_count, .Release = mover_count, .SetFillMode = mover_mode, .SetSegmentFlags = mover_mode,
        .BeginFigure = mover_begin, .AddLines = mover_lines, .AddBeziers = mover_beziers, .EndFigure = mover_end, .Close = mover_close};
    Mover m = {{&v}, to, x, y};
    return run->face->v->GetGlyphRunOutline(run->face, run->size, run->glyphs, run->advances, run->offsets, run->n, run->sideways, run->level & 1, &m.base);
}

static void draw_run(BnPoint at, const BnGlyphs *run, BnBrush *ink, UINT32 measuring) {
    BnMatrix m = bn_gfx.world;
    BnSink *s;
    BnGeometry *g = NULL;
    /* Huge letters are shapes. As pictures they would take memory for all of the text at that size,
     * also for what is far outside of the window. */
    if (run->size * bn_gfx.scale * max(hypotf(m.a, m.b), hypotf(m.c, m.d)) > 300) g = bn_path(&s);
    if (!g) { bn_gfx.dc->v->DrawGlyphRun(bn_gfx.dc, at, run, ink, measuring); return; }
    s->v->SetFillMode(s, BN_FILL_WINDING);
    HRESULT hr = outline_of(run, s, at.x, at.y);
    if (SUCCEEDED(s->v->Close(s)) && SUCCEEDED(hr)) bn_gfx.dc->v->FillGeometry(bn_gfx.dc, g, ink, NULL);
    s->v->Release(s);
    BN_FREE(g);
}

static HRESULT BN_CALL drawer_glyphs(BnDrawer *me, void *cx, float x, float y, UINT32 measuring, const BnGlyphs *run, const BnGlyphText *text, IUnknown *mark) {
    Drawer *d = (Drawer *)me;
    (void)cx;
    if (!real_line(d, &y)) return S_OK;
    x += d->x;
    if (d->outline) return outline_of(run, d->outline, x, y);
    BnPoint at = {x, snap_y(y)};
    BnColorRuns *runs = NULL;
    if (FAILED(dwrite->v->TranslateColorGlyphRun(dwrite, at.x, at.y, run, text, measuring, NULL, 0, &runs)) || !runs) {
        draw_run(at, run, ink_of(d, mark), measuring);
        return S_OK;
    }
    /* Emoji and the like: several runs on top of each other, each in its own color. */
    for (BOOL more = FALSE; SUCCEEDED(runs->v->MoveNext(runs, &more)) && more;) {
        const BnColorRun *c;
        if (FAILED(runs->v->GetCurrentRun(runs, &c))) break;
        BnPoint p = {c->x, c->y};
        BnBrush *brush = ink_of(d, mark);
        if (c->palette != 0xffff) {
            BnRgba color = c->color;
            color.a *= bn_gfx.opacity;
            brush = bn_solid(0xff);
            brush->v->SetColor(brush, &color);
        }
        draw_run(p, &c->run, brush, measuring);
    }
    runs->v->Release(runs);
    return S_OK;
}

static HRESULT line_across(Drawer *d, float x, float y, float width, float offset, float thickness, IUnknown *mark) {
    if (!real_line(d, &y)) return S_OK;
    thickness = max(thickness, 1 / bn_gfx.scale);
    float top = snap_y(snap_y(y) + offset);
    BnBox b = {d->x + x, top, d->x + x + width, snap_y(top + thickness)};
    if (b.bottom <= b.top) b.bottom = b.top + thickness;
    if (d->outline) {
        BnRound r = {b, {0, 0, 0, 0}, {0, 0, 0, 0}};
        bn_add_round(d->outline, &r);
    } else {
        bn_gfx.dc->v->FillRectangle(bn_gfx.dc, &b, ink_of(d, mark));
    }
    return S_OK;
}
static HRESULT BN_CALL drawer_underline(BnDrawer *me, void *cx, float x, float y, const BnUnderline *u, IUnknown *mark) {
    (void)cx;
    return line_across((Drawer *)me, x, y, u->width, u->offset, u->thickness, mark);
}
static HRESULT BN_CALL drawer_strike(BnDrawer *me, void *cx, float x, float y, const BnStrike *u, IUnknown *mark) {
    (void)cx;
    return line_across((Drawer *)me, x, y, u->width, u->offset, u->thickness, mark);
}
static HRESULT BN_CALL drawer_object(BnDrawer *me, void *cx, float x, float y, IUnknown *object, BOOL sideways, BOOL rtl, IUnknown *mark) {
    (void)me; (void)cx; (void)x; (void)y; (void)object; (void)sideways; (void)rtl; (void)mark;
    return S_OK;
}
static const BnDrawerVtbl drawer_vtbl = {drawer_query, drawer_count, drawer_count, no_snapping, drawer_transform, drawer_scale, drawer_glyphs, drawer_underline, drawer_strike, drawer_object};

/* ---- where the characters are ---- */

static HRESULT BN_CALL finder_glyphs(BnDrawer *me, void *cx, float x, float y, UINT32 measuring, const BnGlyphs *run, const BnGlyphText *text, IUnknown *mark) {
    BnPara *p = cx;
    BOOL back = run->level & 1;
    (void)me; (void)measuring; (void)mark;
    if (!text || !text->clusters) return S_OK;
    for (UINT32 i = 0, k; i < text->len; i = k) {
        for (k = i + 1; k < text->len && text->clusters[k] == text->clusters[i];) k++;
        UINT32 end = k < text->len ? text->clusters[k] : run->n;
        float width = 0;
        for (UINT32 g = text->clusters[i]; g < end; g++) width += run->advances[g];
        if (p->n_cells == p->room) {
            p->room = max(p->room * 2, p->shown_len + 1);
            Cell *more = realloc(p->cells, (size_t)p->room * sizeof *more);
            if (!more) return E_OUTOFMEMORY;
            p->cells = more;
        }
        p->cells[p->n_cells++] = (Cell){text->at + i, k - i, (UINT32)max(y / PITCH, 0), back ? x - width : x, width, back};
        x += back ? -width : width;
    }
    return S_OK;
}
static HRESULT BN_CALL finder_underline(BnDrawer *me, void *cx, float x, float y, const BnUnderline *u, IUnknown *mark) {
    (void)me; (void)cx; (void)x; (void)y; (void)u; (void)mark;
    return S_OK;
}
static HRESULT BN_CALL finder_strike(BnDrawer *me, void *cx, float x, float y, const BnStrike *u, IUnknown *mark) {
    (void)me; (void)cx; (void)x; (void)y; (void)u; (void)mark;
    return S_OK;
}
static const BnDrawerVtbl finder_vtbl = {drawer_query, drawer_count, drawer_count, no_snapping, drawer_transform, drawer_scale, finder_glyphs, finder_underline, finder_strike, drawer_object};

static int by_line(const void *a, const void *b) {
    const Cell *x = a, *y = b;
    return x->line != y->line ? (x->line > y->line) - (x->line < y->line) : (x->at > y->at) - (x->at < y->at);
}

/* Has the layout draw to nowhere, which tells the place of every character. */
static void find_cells(BnPara *p) {
    BnDrawer finder = {&finder_vtbl};
    if (p->cells || !p->layout) return;
    p->layout->v->Draw(p->layout, p, &finder, 0, 0);
    if (!p->cells) p->cells = bn_alloc(sizeof *p->cells);
    BOOL sorted = TRUE;
    for (UINT32 i = 1; i < p->n_cells; i++) sorted &= p->cells[i].line >= p->cells[i - 1].line;
    if (!sorted) qsort(p->cells, p->n_cells, sizeof *p->cells, by_line);
    for (UINT32 i = 0, at = 0; i < p->n_lines; i++) {
        while (at < p->n_cells && p->cells[at].line < i) at++;
        p->lines[i].cell = at;
    }
}

/* The line that a shown character is on. */
static UINT32 line_of(const BnPara *p, UINT32 at) {
    UINT32 from = 0, to = p->n_lines ? p->n_lines - 1 : 0;
    while (from < to) {
        UINT32 mid = (from + to + 1) / 2;
        if (p->lines[mid].from <= at) from = mid; else to = mid - 1;
    }
    return from;
}

static UINT32 line_at(const BnPara *p, float y) {
    UINT32 from = 0, to = p->n_lines ? p->n_lines - 1 : 0;
    while (from < to) {
        UINT32 mid = (from + to + 1) / 2;
        if (p->lines[mid].top <= y) from = mid; else to = mid - 1;
    }
    return from;
}

/* Into how many equal parts a cell is divided: a ligature into its letters, anything else into one. */
static UINT32 parts_of(const BnPara *p, const Cell *c) {
    for (UINT32 i = 0; i < c->len && c->at + i < p->shown_len; i++) if (c->len > 1 && !IsCharAlphaW(p->shown[c->at + i])) return 1;
    return c->len;
}

/* Fills behind the shown characters from `from` to `to`; the whole line high, or as high as the font. */
static void fill_behind(BnPara *p, UINT32 from, UINT32 to, float x, float y, const BnFontInfo *f, uint32_t color) {
    BnBox b = {0, 0, 0, 0};
    UINT32 line = UINT32_MAX;
    if (from >= to || !p->n_lines) return;
    find_cells(p);
    UINT32 last_line = line_of(p, to - 1);
    for (UINT32 i = p->lines[line_of(p, from)].cell; i < p->n_cells && p->cells[i].line <= last_line; i++) {
        const Cell *c = &p->cells[i];
        if (c->at + c->len <= from || c->at >= to) continue;
        UINT32 parts = parts_of(p, c);
        float part = c->width / (float)parts, first = 0, last = c->width;
        if (parts > 1 && from > c->at) first = part * (float)(from - c->at);
        if (parts > 1 && to < c->at + c->len) last = part * (float)(to - c->at);
        float left = x + c->left + (c->back ? c->width - last : first), right = x + c->left + (c->back ? c->width - first : last);
        const Line *l = &p->lines[c->line];
        if (c->line == line && (fabsf(left - b.right) < 0.01f || fabsf(right - b.left) < 0.01f)) {
            /* In one piece with the one before, so that no seam shows. */
            b.left = min(b.left, left);
            b.right = max(b.right, right);
            continue;
        }
        if (line != UINT32_MAX) bn_fill_box(b, color);
        line = c->line;
        b.left = left;
        b.right = right;
        b.top = snap_y(f ? y + l->baseline - f->ascent : y + l->top);
        b.bottom = snap_y(f ? y + l->baseline + f->descent : y + l->top + l->height);
    }
    if (line != UINT32_MAX) bn_fill_box(b, color);
}

/* The first shown character that is from `at` or later in the text. */
static UINT32 shown_from(const BnPara *p, UINT32 at) {
    UINT32 from = 0, to = p->shown_len;
    while (from < to) {
        UINT32 mid = (from + to) / 2;
        if (p->source[mid] < at) from = mid + 1; else to = mid;
    }
    return from;
}

void bn_para_draw(BnPara *p, float x, float y, float width, uint32_t ink) {
    if (!lay_out(p, width)) return;
    for (int i = 0; i < p->n_spans && p->colored; i++) {
        const Span *s = &p->spans[i];
        if (s->bg & 0xff) fill_behind(p, shown_from(p, s->from), shown_from(p, s->to), x, y, &s->font, s->bg);
    }
    if (p->sel_to > p->sel_from) {
        fill_behind(p, shown_from(p, p->sel_from), shown_from(p, p->sel_to), x, y, NULL, (bn_system_color(COLOR_HIGHLIGHT) & 0xffffff00) | 0x66);
    }
    Drawer d = {{&drawer_vtbl}, p, x, y, -1e9f, 1e9f, ink, NULL, NULL};
    BnMatrix back;
    if (bn_invert(bn_gfx.world, &back)) {
        BnBox seen = bn_box_of(back, bn_gfx.clip);
        d.top = seen.top;
        d.bottom = seen.bottom;
    }
    p->layout->v->Draw(p->layout, NULL, &d.base, 0, 0);
}

/* ---- selecting ---- */

UINT32 bn_para_at(BnPara *p, float x, float y) {
    if (!p->layout || !p->n_lines) return 0;
    if (y < 0) return 0;
    if (y >= p->h) return p->len;
    find_cells(p);
    const Cell *best = NULL;
    float least = 1e9f;
    UINT32 i = line_at(p, y);
    for (UINT32 k = p->lines[i].cell; k < p->n_cells && p->cells[k].line == i; k++) {
        const Cell *c = &p->cells[k];
        float off = x < c->left ? c->left - x : x > c->left + c->width ? x - c->left - c->width : 0;
        if (off < least) { least = off; best = c; }
    }
    if (!best) return p->lines[i].from < p->shown_len ? p->source[p->lines[i].from] : p->len; /* an empty line */
    float in = best->width > 0 ? min(max((x - best->left) / best->width, 0), 1) : 0;
    UINT32 parts = parts_of(p, best);
    UINT32 at = best->at + (UINT32)roundf((best->back ? 1 - in : in) * (float)parts) * (best->len / parts);
    return at < p->shown_len ? p->source[at] : p->len;
}

/* The position of the letter at a point, or FALSE if there is none. */
static BOOL letter_under(BnPara *p, float x, float y, UINT32 *at) {
    if (!p->linked || !p->layout || !p->n_lines || !(y >= 0 && y < p->h)) return FALSE;
    find_cells(p);
    UINT32 i = line_at(p, y);
    for (UINT32 k = p->lines[i].cell; k < p->n_cells && p->cells[k].line == i; k++) {
        const Cell *c = &p->cells[k];
        if (x < c->left || x >= c->left + c->width || c->at >= p->shown_len) continue;
        *at = p->source[c->at];
        return TRUE;
    }
    return FALSE;
}

const char *bn_para_link(BnPara *p, float x, float y) {
    UINT32 at;
    return letter_under(p, x, y, &at) ? p->spans[span_at(p, at)].link : NULL;
}

int bn_para_links(const BnPara *p, int n, UINT32 *from, UINT32 *to) {
    const char *last = NULL;
    int found = 0;
    for (int i = 0; i < p->n_spans && p->linked; i++) {
        const Span *s = &p->spans[i];
        if (s->from == s->to) continue;
        /* One link may have several styles. */
        BOOL goes_on = s->link && last && strcmp(s->link, last) == 0;
        if (s->link && !goes_on && ++found == n) *from = s->from;
        if (s->link && found == n) *to = s->to;
        last = s->link;
    }
    return found;
}

int bn_para_link_under(BnPara *p, float x, float y) {
    UINT32 at, from = 0, to = 0;
    if (!letter_under(p, x, y, &at)) return 0;
    for (int n = bn_para_links(p, -1, NULL, NULL); n > 0; n--) {
        bn_para_links(p, n, &from, &to);
        if (at >= from && at < to) return n;
    }
    return 0;
}

const char *bn_para_address(const BnPara *p, int n) {
    UINT32 from = 0, to = 0;
    return n > 0 && bn_para_links(p, n, &from, &to) >= n ? p->spans[span_at(p, from)].link : NULL;
}

BnBox bn_para_box(BnPara *p, float width, UINT32 from, UINT32 to) {
    BnBox all = {0, 0, 0, 0};
    if (from >= to || !lay_out(p, width) || !p->n_lines) return all;
    find_cells(p);
    from = shown_from(p, from);
    to = shown_from(p, to);
    BOOL any = FALSE;
    for (UINT32 i = 0; i < p->n_cells; i++) {
        const Cell *c = &p->cells[i];
        if (c->at + c->len <= from || c->at >= to) continue;
        const Line *l = &p->lines[c->line];
        BnBox b = {c->left, l->top, c->left + c->width, l->top + l->height};
        if (any) { b.left = min(b.left, all.left); b.top = min(b.top, all.top); b.right = max(b.right, all.right); b.bottom = max(b.bottom, all.bottom); }
        all = b;
        any = TRUE;
    }
    return all;
}

BOOL bn_para_has_link(const BnPara *p, const char *address) {
    if (!p->linked || !address) return p->linked;
    for (int i = 0; i < p->n_spans; i++) if (p->spans[i].link && strcmp(p->spans[i].link, address) == 0) return TRUE;
    return FALSE;
}

void bn_para_select(BnPara *p, UINT32 from, UINT32 to) {
    p->sel_from = min(min(from, to), p->len);
    p->sel_to = min(max(from, to), p->len);
}

BOOL bn_para_selection(const BnPara *p, UINT32 *from, UINT32 *to) {
    *from = p->sel_from;
    *to = p->sel_to;
    return p->sel_to > p->sel_from;
}

static int letter_kind(WCHAR c) { return IsCharAlphaNumericW(c) || c == L'_' || c == L'\'' || c == 0x2019 || (c >= 0xd800 && c < 0xe000) ? 1 : c == L' ' || c == L'\t' ? 2 : 3; }

void bn_para_word(const BnPara *p, UINT32 at, UINT32 *from, UINT32 *to) {
    if (at >= p->len && at) at = p->len - 1;
    *from = *to = at;
    if (!p->len) return;
    int kind = letter_kind(p->text[at]);
    *to = at + 1;
    if (kind == 3) return;
    while (*from && letter_kind(p->text[*from - 1]) == kind) --*from;
    while (*to < p->len && letter_kind(p->text[*to]) == kind) ++*to;
}

/* ---- single runs, for drawings and hints ---- */

BnLayout *bn_line_layout(const BnTextStyle *t, const WCHAR *text, int len, float width, BnExtent *size) {
    BnFontInfo f = bn_font_info(t);
    BnLayout *l = new_layout(text, (UINT32)len, &f, width > 0 ? width : 1e6f);
    memset(size, 0, sizeof *size);
    if (!l) return NULL;
    BnRange all = {0, (UINT32)len};
    size->baseline = f.ascent + (f.line - f.ascent - f.descent) / 2;
    l->v->SetWordWrapping(l, width > 0 ? BN_WRAP_EMERGENCY : BN_WRAP_NO);
    if (width > 0) l->v->SetReadingDirection(l, bn_runs_left(text, len) ? BN_READ_RTL : BN_READ_LTR);
    l->v->SetLineSpacing(l, BN_SPACING_UNIFORM, f.line, size->baseline);
    if (t->spacing != 0) l->v->SetCharacterSpacing(l, 0, t->spacing, 0, all);
    if (t->decoration & 1) l->v->SetUnderline(l, TRUE, all);
    if (t->decoration & 2) l->v->SetStrikethrough(l, TRUE, all);
    BnTextSize m;
    if (SUCCEEDED(l->v->GetMetrics(l, &m))) {
        size->w = m.width_all;
        size->h = (float)m.lines * f.line;
    }
    return l;
}

void bn_line_draw(BnLayout *l, float x, float y, BnBrush *ink) {
    Drawer d = {{&drawer_vtbl}, NULL, x, y, 0, 0, 0, ink, NULL};
    l->v->Draw(l, NULL, &d.base, 0, 0);
}

BnGeometry *bn_line_outline(BnLayout *l, float x, float y) {
    BnSink *s;
    BnGeometry *g = bn_path(&s);
    if (!g) return NULL;
    s->v->SetFillMode(s, BN_FILL_WINDING);
    Drawer d = {{&drawer_vtbl}, NULL, x, y, 0, 0, 0, NULL, s};
    l->v->Draw(l, NULL, &d.base, 0, 0);
    HRESULT hr = s->v->Close(s);
    s->v->Release(s);
    if (FAILED(hr)) BN_FREE(g);
    return g;
}

void bn_text_stop(void) {
    for (int i = 1; i < n_fallbacks; i++) { BN_FREE(fallbacks[i].font); fallbacks[i].epoch = 0; }
    BN_FREE(fonts);
    BN_FREE(dwrite);
}
