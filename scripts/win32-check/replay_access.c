/* The page as a screen reader has it, through UI Automation. */
#include "replay.h"
#include "win32_access.h"
#include <uiautomationclient.h>

/* ---- what a screen reader finds, through a client of UI Automation in a thread of its own ---- */

static const struct { int id; const char *name; } kinds[] = {{50000, "button"}, {50002, "checkbox"}, {50003, "combo"}, {50004, "edit"}, {50005, "link"}, {50006, "image"}, {50007, "item"}, {50008, "list"}, {50011, "menuitem"}, {50012, "progress"},
    {50013, "radio"}, {50015, "slider"}, {50016, "spinner"}, {50017, "status"}, {50018, "tabs"}, {50019, "tab"}, {50020, "text"}, {50026, "group"}, {50029, "data"}, {50032, "window"}, {50033, "pane"}, {50035, "header"}, {50036, "table"}};
static const char *kind_name(int type) {
    for (size_t i = 0; i < ARRAYSIZE(kinds); i++) if (kinds[i].id == type) return kinds[i].name;
    return "?";
}

static char lines[8000];
static size_t lines_len;
static void note(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(lines + lines_len, sizeof lines - lines_len, format, args);
    va_end(args);
    if (n > 0) lines_len = min(lines_len + (size_t)n, sizeof lines - 1);
}
static void note_words(const char *before, const WCHAR *w) {
    char *t = w && *w ? bn_narrow(w, -1) : NULL;
    if (t) note("%s%s", before, t);
    free(t);
}

static IUIAutomation *reader;
static IUIAutomationCondition *shown;
static volatile LONG reader_done;

/* One line for each element: its kind, name and help, further in the deeper it is. */
static void read_element(IUIAutomationElement *e, int deep) {
    BSTR name = NULL;
    VARIANT help;
    CONTROLTYPEID type = 0;
    IUIAutomationElement_get_CurrentControlType(e, &type);
    IUIAutomationElement_get_CurrentName(e, &name);
    VariantInit(&help);
    IUIAutomationElement_GetCurrentPropertyValueEx(e, UIA_HelpTextPropertyId, TRUE, &help);
    note("%*s%s", deep, "", kind_name(type));
    note_words(" ", name);
    if (V_VT(&help) == VT_BSTR) note_words(" - ", V_BSTR(&help));
    note("\n");
    SysFreeString(name);
    VariantClear(&help);
    IUIAutomationElementArray *in = NULL;
    int n = 0;
    if (FAILED(IUIAutomationElement_FindAll(e, TreeScope_Children, shown, &in)) || !in) return;
    IUIAutomationElementArray_get_Length(in, &n);
    for (int i = 0; i < n; i++) {
        IUIAutomationElement *c = NULL;
        if (FAILED(IUIAutomationElementArray_GetElement(in, i, &c)) || !c) continue;
        read_element(c, deep + 1);
        IUIAutomationElement_Release(c);
    }
    IUIAutomationElementArray_Release(in);
}
static DWORD WINAPI read_window(void *arg) {
    (void)arg;
    IUIAutomationElement *window = NULL;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (!reader) CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void **)&reader);
    if (reader && !shown) IUIAutomation_get_ControlViewCondition(reader, &shown);
    if (reader && shown) IUIAutomation_ElementFromHandle(reader, bn_host.window, &window);
    if (window) {
        read_element(window, 0);
        IUIAutomationElement_Release(window);
    }
    InterlockedExchange(&reader_done, 1);
    bn_wake();
    return 0;
}
static const char *read_aloud(void) {
    lines[0] = 0;
    lines_len = 0;
    InterlockedExchange(&reader_done, 0);
    HANDLE t = CreateThread(NULL, 0, read_window, NULL, 0, NULL);
    for (double end = bn_now() + 90000; !InterlockedCompareExchange(&reader_done, 0, 0) && bn_now() < end;) said(0);
    if (t) CloseHandle(t);
    return lines;
}

/* ---- and what the elements say themselves, whoever asks ---- */

enum { ROOT_OBJECT = -25 };
static IRawElementProviderFragment *window_element;

static LRESULT WINAPI keep_element(HWND w, WPARAM wp, LPARAM lp, IRawElementProviderSimple *p) {
    (void)w; (void)wp; (void)lp;
    if (p) IUnknown_QueryInterface((IUnknown *)p, &IID_IRawElementProviderFragment, (void **)&window_element);
    return 0;
}
static VARIANT asked(IRawElementProviderFragment *f, int id) {
    VARIANT v;
    IRawElementProviderSimple *s = NULL;
    VariantInit(&v);
    IUnknown_QueryInterface((IUnknown *)f, &IID_IRawElementProviderSimple, (void **)&s);
    if (s) { s->lpVtbl->GetPropertyValue(s, id, &v); s->lpVtbl->Release(s); }
    return v;
}
static void *pattern(IRawElementProviderFragment *f, int id) {
    IUnknown *p = NULL;
    IRawElementProviderSimple *s = NULL;
    IUnknown_QueryInterface((IUnknown *)f, &IID_IRawElementProviderSimple, (void **)&s);
    if (s) { s->lpVtbl->GetPatternProvider(s, id, &p); s->lpVtbl->Release(s); }
    return p;
}
static IRawElementProviderFragment *step_to(IRawElementProviderFragment *f, enum NavigateDirection to) {
    IRawElementProviderFragment *out = NULL;
    f->lpVtbl->Navigate(f, to, &out);
    return out;
}
#define DROP(p) ((IUnknown *)(p))->lpVtbl->Release((IUnknown *)(p))

/* The state of an element, by the patterns it has. */
static void note_states(IRawElementProviderFragment *f) {
    VARIANT v = asked(f, UIA_IsEnabledPropertyId);
    if (V_VT(&v) == VT_BOOL && !V_BOOL(&v)) note(" off");
    v = asked(f, UIA_LocalizedControlTypePropertyId);
    if (V_VT(&v) == VT_BSTR) note_words(" is a ", V_BSTR(&v));
    VariantClear(&v);
    v = asked(f, UIA_HeadingLevelPropertyId);
    if (V_VT(&v) == VT_I4) note(" level %ld", V_I4(&v) - 80050);
    v = asked(f, UIA_LiveSettingPropertyId);
    if (V_VT(&v) == VT_I4) note(" live %ld", V_I4(&v));
    void *p = pattern(f, UIA_InvokePatternId);
    if (p) { note(" can be pressed"); DROP(p); }
    p = pattern(f, UIA_TogglePatternId);
    if (p) { enum ToggleState t = 9; ((IToggleProvider *)p)->lpVtbl->get_ToggleState(p, &t); note(" checked %d", (int)t); DROP(p); }
    p = pattern(f, UIA_ExpandCollapsePatternId);
    if (p) { enum ExpandCollapseState t = 9; ((IExpandCollapseProvider *)p)->lpVtbl->get_ExpandCollapseState(p, &t); note(" open %d", (int)t); DROP(p); }
    p = pattern(f, UIA_SelectionItemPatternId);
    if (p) { BOOL t = 9; ((ISelectionItemProvider *)p)->lpVtbl->get_IsSelected(p, &t); note(" selected %d", t); DROP(p); }
    p = pattern(f, UIA_RangeValuePatternId);
    if (p) {
        double at = -1, lo = -1, hi = -1;
        IRangeValueProvider *r = p;
        r->lpVtbl->get_Value(r, &at);
        r->lpVtbl->get_Minimum(r, &lo);
        r->lpVtbl->get_Maximum(r, &hi);
        note(" at %g of %g to %g", at, lo, hi);
        DROP(p);
    }
    p = pattern(f, UIA_ValuePatternId);
    if (p) {
        BSTR t = NULL;
        BOOL fixed = FALSE;
        ((IValueProvider *)p)->lpVtbl->get_Value(p, &t);
        ((IValueProvider *)p)->lpVtbl->get_IsReadOnly(p, &fixed);
        for (WCHAR *c = t; c && *c; c++) if (*c == L'\n' || *c == L'\r') *c = L'/';
        note_words(" says ", t);
        if (fixed) note(" fixed");
        SysFreeString(t);
        DROP(p);
    }
    p = pattern(f, UIA_GridPatternId);
    if (p) { int r = 0, c = 0; ((IGridProvider *)p)->lpVtbl->get_RowCount(p, &r); ((IGridProvider *)p)->lpVtbl->get_ColumnCount(p, &c); note(" %d x %d", r, c); DROP(p); }
    p = pattern(f, UIA_GridItemPatternId);
    if (p) { int r = 0, c = 0; ((IGridItemProvider *)p)->lpVtbl->get_Row(p, &r); ((IGridItemProvider *)p)->lpVtbl->get_Column(p, &c); note(" in %d,%d", r, c); DROP(p); }
    p = pattern(f, UIA_ScrollPatternId);
    if (p) { double at = -1, page = -1; ((IScrollProvider *)p)->lpVtbl->get_VerticalScrollPercent(p, &at); ((IScrollProvider *)p)->lpVtbl->get_VerticalViewSize(p, &page); note(" scrolled %.0f%%, shows %.0f%%", at, page); DROP(p); }
}
int lost_elements; /* those whose neighbors say otherwise than they do */
static void ask_element(IRawElementProviderFragment *f, int deep) {
    VARIANT type = asked(f, UIA_ControlTypePropertyId), name = asked(f, UIA_NamePropertyId);
    if (deep) {
        note("%*s%s", deep, "", kind_name(V_VT(&type) == VT_I4 ? V_I4(&type) : 0));
        if (V_VT(&name) == VT_BSTR) note_words(" ", V_BSTR(&name));
        note(":");
        note_states(f);
        note("\n");
    }
    VariantClear(&name);
    IRawElementProviderFragment *c = step_to(f, NavigateDirection_FirstChild), *last = NULL;
    while (c) {
        IRawElementProviderFragment *up = step_to(c, NavigateDirection_Parent), *next = step_to(c, NavigateDirection_NextSibling), *back = next ? step_to(next, NavigateDirection_PreviousSibling) : NULL;
        if (up != f || (next && back != c)) { note("this one is not where it says\n"); lost_elements++; }
        ask_element(c, deep + 1);
        if (up) DROP(up);
        if (back) DROP(back);
        if (last) DROP(last);
        last = c;
        c = next;
    }
    IRawElementProviderFragment *end = step_to(f, NavigateDirection_LastChild);
    if (end != last) { note("the last one is not the last one\n"); lost_elements++; }
    if (end) DROP(end);
    if (last) DROP(last);
}
/* Has the window hand out its element, and hears what it tells of changes. */
static char told[1000];
static void tell(IRawElementProviderSimple *p, const char *what) {
    VARIANT v;
    VariantInit(&v);
    p->lpVtbl->GetPropertyValue(p, UIA_NamePropertyId, &v);
    char *t = V_VT(&v) == VT_BSTR ? bn_narrow(V_BSTR(&v), -1) : NULL;
    size_t n = strlen(told);
    snprintf(told + n, sizeof told - n, "%s%s %s", n ? "; " : "", t ? t : "window", what);
    free(t);
    VariantClear(&v);
}
static HRESULT WINAPI tell_event(IRawElementProviderSimple *p, EVENTID id) {
    tell(p, id == UIA_AutomationFocusChangedEventId ? "focus" : id == UIA_Invoke_InvokedEventId ? "pressed" : id == UIA_LiveRegionChangedEventId ? "live" : id == UIA_Text_TextChangedEventId ? "typed" : id == UIA_Text_TextSelectionChangedEventId ? "selection" : "event");
    return S_OK;
}
static HRESULT WINAPI tell_change(IRawElementProviderSimple *p, PROPERTYID id, VARIANT was, VARIANT is) {
    char what[200];
    const char *name = id == UIA_NamePropertyId ? "name" : id == UIA_ToggleToggleStatePropertyId ? "checked" : id == UIA_ValueValuePropertyId ? "says" : id == UIA_RangeValueValuePropertyId ? "at" : id == UIA_IsEnabledPropertyId ? "enabled" : "other";
    char *t = V_VT(&is) == VT_BSTR ? bn_narrow(V_BSTR(&is), -1) : NULL;
    (void)was;
    if (t) snprintf(what, sizeof what, "%s=%s", name, t);
    else snprintf(what, sizeof what, "%s=%g", name, V_VT(&is) == VT_R8 ? V_R8(&is) : V_VT(&is) == VT_I4 ? (double)V_I4(&is) : V_BOOL(&is) != 0);
    free(t);
    tell(p, what);
    return S_OK;
}
static HRESULT WINAPI tell_structure(IRawElementProviderSimple *p, enum StructureChangeType what, int *id, int len) { (void)what; (void)id; (void)len; tell(p, "structure"); return S_OK; }
static HRESULT WINAPI tell_words(IRawElementProviderSimple *p, int kind, int how, BSTR text, BSTR of) {
    char *t = bn_narrow(text, -1), what[300];
    (void)kind; (void)of;
    snprintf(what, sizeof what, "says %s (%d)", t, how);
    free(t);
    tell(p, what);
    return S_OK;
}
static BOOL WINAPI always(void) { return TRUE; }
static const char *ask_window(void) {
    if (!window_element) {
        SendMessageW(bn_host.window, WM_GETOBJECT, 0, ROOT_OBJECT); /* loads it */
        bn_uia.answer = keep_element;
        bn_uia.raise = tell_event;
        bn_uia.changed = tell_change;
        bn_uia.structure = tell_structure;
        bn_uia.notify = tell_words;
        bn_uia.listening = always;
        SendMessageW(bn_host.window, WM_GETOBJECT, 0, ROOT_OBJECT);
        said(0);
        told[0] = 0;
    }
    lines[0] = 0;
    lines_len = 0;
    if (window_element) ask_element(window_element, 0);
    return lines;
}
const char *read_names(void) { return ask_window(); }
void drop_element(void) {
    if (window_element) DROP(window_element);
    window_element = NULL;
}
static const char *was_told(void) {
    static char out[1000];
    bn_access_changed();
    said(0);
    memcpy(out, told, sizeof out);
    told[0] = 0;
    return out;
}
static IRawElementProviderFragment *element(const char *path) {
    IRawElementProviderFragment *f = NULL;
    BnView *v = view_at(path);
    if (!v->provider) { printf("FAIL  %s has no element\n", path); exit(2); }
    IRawElementProviderSimple *s = bn_element_simple(v->provider);
    IUnknown_QueryInterface((IUnknown *)s, &IID_IRawElementProviderFragment, (void **)&f);
    s->lpVtbl->Release(s);
    return f;
}

static void show_lines(const char *name, const char *got, const char *want) {
    int line = 1;
    const char *a = got, *b = want;
    while (*a && *a == *b) { line += *a == '\n'; a++; b++; }
    while (a > got && a[-1] != '\n') { a--; b--; }
    if (getenv("SHOW")) printf("%s", got);
    check(name, strcmp(got, want) == 0, "line %d: got  %.*s\n                want %.*s", line, (int)strcspn(a, "\n"), a, (int)strcspn(b, "\n"), b);
}

/* ---- the pages ---- */

/* Uses the controls of the page as a screen reader or a program for speech input does. */
static void use_elements(void) {
    void *p = pattern(element("buttons/press"), UIA_InvokePatternId);
    ((IInvokeProvider *)p)->lpVtbl->Invoke(p);
    same("pressing", said(MAIN), "press buttons/press=1");
    same("tells", was_told(), "Press 0 pressed");
    p = pattern(element("buttons/off"), UIA_InvokePatternId);
    check("what is off cannot be pressed", ((IInvokeProvider *)p)->lpVtbl->Invoke(p) == BN_E_NOT_ENABLED && !*said(MAIN), "%s", said_text);
    p = pattern(element("ticks/tick"), UIA_TogglePatternId);
    ((IToggleProvider *)p)->lpVtbl->Toggle(p);
    same("ticking", said(MAIN), "toggle ticks/tick=0");
    same("tells", was_told(), "Tick checked=0");
    ((IToggleProvider *)p)->lpVtbl->Toggle(p);
    said(ANY);
    p = pattern(element("lines/level"), UIA_RangeValuePatternId);
    ((IRangeValueProvider *)p)->lpVtbl->SetValue(p, 55);
    same("sliding", said(MAIN), "number lines/level=55");
    ((IRangeValueProvider *)p)->lpVtbl->SetValue(p, 30);
    said(MAIN);
    check("not beyond the end", ((IRangeValueProvider *)p)->lpVtbl->SetValue(p, 101) == E_INVALIDARG && !*said(MAIN), "%s", said_text);
    p = pattern(element("big-box/big"), UIA_ValuePatternId);
    check("a fixed text cannot be set", ((IValueProvider *)p)->lpVtbl->SetValue(p, L"other") == BN_E_NOT_SUPPORTED, "it can");
    was_told();
    p = pattern(element("hint-box/hint"), UIA_ValuePatternId);
    ((IValueProvider *)p)->lpVtbl->SetValue(p, L"Said");
    same("writing", said(MAIN), "text hint-box/hint=Said");
    check("tells", strstr(was_told(), "Say something says=Said") != NULL, "nothing of it");
    ((IValueProvider *)p)->lpVtbl->SetValue(p, L"");
    said(ANY);

    BnView *list = view_at("last/list");
    double rx, ry;
    bn_scroll_room(list, &rx, &ry);
    p = pattern(element("last/list"), UIA_ScrollPatternId);
    ((IScrollProvider *)p)->lpVtbl->SetScrollPercent(p, -1, 100);
    said(0);
    check("scrolling", list->at_y == ry, "to %g of %g", list->at_y, ry);
    p = pattern(element("last/list/row-0/t"), UIA_ScrollItemPatternId);
    ((IScrollItemProvider *)p)->lpVtbl->ScrollIntoView(p);
    said_for(600, 0);
    check("bringing into view", list->at_y < 6, "at %g", list->at_y);

    IRawElementProviderFragment *name = element("name-box/name"), *got = NULL;
    IRawElementProviderFragmentRoot *root = NULL;
    name->lpVtbl->SetFocus(name);
    said(0);
    IUnknown_QueryInterface((IUnknown *)window_element, &IID_IRawElementProviderFragmentRoot, (void **)&root);
    root->lpVtbl->GetFocus(root, &got);
    check("giving the focus", bn_host.focus == view_at("name-box/name") && got == name, "it is elsewhere");
    double x, y;
    middle_of("buttons/press", &x, &y);
    POINT at = on_screen(x, y);
    root->lpVtbl->ElementProviderFromPoint(root, at.x, at.y, &got);
    check("what is at a point", got == element("buttons/press"), "something else");
    struct UiaRect r;
    name->lpVtbl->get_BoundingRectangle(name, &r);
    const Frame *f = frame_at("name-box/name");
    at = on_screen(f->x, f->y);
    check("where it is", fabs(r.left - at.x) <= 1 && fabs(r.top - at.y) <= 1 && fabs(r.width - f->w * bn_host.scale) <= 1 && fabs(r.height - f->h * bn_host.scale) <= 1, "%g,%g %gx%g", r.left, r.top, r.width, r.height);

    /* The text of a field, for reading by lines, words and letters. */
    ITextProvider *text = pattern(element("note-box/note"), UIA_TextPatternId);
    ITextRangeProvider *all = NULL, *part = NULL;
    BSTR t = NULL;
    int moved = 0;
    text->lpVtbl->get_DocumentRange(text, &all);
    all->lpVtbl->GetText(all, -1, &t);
    check("the text of a field", t && wcsncmp(t, L"One line", 8) == 0 && wcslen(t) >= 73, "%ls", t ? t : L"none");
    all->lpVtbl->Clone(all, &part);
    part->lpVtbl->MoveEndpointByRange(part, TextPatternRangeEndpoint_End, part, TextPatternRangeEndpoint_Start);
    part->lpVtbl->ExpandToEnclosingUnit(part, TextUnit_Word);
    part->lpVtbl->GetText(part, -1, &t);
    check("its first word", t && wcsncmp(t, L"One", 3) == 0 && wcslen(t) <= 4, "'%ls'", t ? t : L"none");
    part->lpVtbl->Move(part, TextUnit_Word, 1, &moved);
    part->lpVtbl->GetText(part, -1, &t);
    check("the next one", moved == 1 && t && wcsncmp(t, L"line", 4) == 0 && wcslen(t) <= 5, "'%ls' after %d", t ? t : L"none", moved);
    part->lpVtbl->GetText(part, INT_MAX, &t);
    check("with room for more than there is", t && wcsncmp(t, L"line", 4) == 0 && wcslen(t) <= 5, "'%ls'", t ? t : L"none");
    part->lpVtbl->Move(part, TextUnit_Line, 1, &moved);
    part->lpVtbl->GetText(part, -1, &t);
    check("the next line", moved == 1 && t && wcsncmp(t, L"Another line", 12) == 0 && wcslen(t) < 60, "'%ls' after %d", t ? t : L"none", moved);
    part->lpVtbl->Select(part);
    int from, to;
    bn_edit_selection(view_at("note-box/note"), &from, &to);
    check("selecting it", from == 9 && to > 40, "%d to %d", from, to);
    ITextRangeProvider *hit = NULL;
    BSTR end = SysAllocString(L"THE END");
    all->lpVtbl->FindText(all, end, FALSE, TRUE, &hit);
    t = NULL;
    if (hit) hit->lpVtbl->GetText(hit, -1, &t);
    check("finding a word", t && wcscmp(t, L"The end") == 0, "'%ls'", t ? t : L"nothing");
}

/* What the controls say to a screen reader, and what it can do with them. */
void read_controls(void) {
    char want[4000], states[4000];
    size_t n = (size_t)snprintf(want, sizeof want, "%s", "window Replay\n button Press 0\n button Off\n button Faded\n button Turned\n checkbox Tick\n checkbox Off\n button Switch\n button Off\n progress\n slider Level\n progress\n progress\n"
        " edit Name\n edit Say something\n edit Password\n edit\n edit Note\n pane\n");
    size_t m = (size_t)snprintf(states, sizeof states, "%s", " button Press 0: can be pressed\n button Off: off can be pressed\n button Faded: can be pressed\n button Turned: can be pressed\n checkbox Tick: checked 1\n checkbox Off: off checked 0\n"
        " button Switch: is a toggle switch checked 1\n button Off: off is a toggle switch checked 0\n progress: is a busy indicator\n slider Level: at 30 of 0 to 100\n progress: at 0.3 of 0 to 1\n progress:\n"
        " edit Name: says Gr\xc3\xbc\xc3\x9f" "e\n edit Say something:\n edit Password: says \xe2\x97\x8f\xe2\x97\x8f\xe2\x97\x8f\xe2\x97\x8f\xe2\x97\x8f\xe2\x97\x8f\n edit: says Big and centered fixed\n"
        " edit Note: says One line/Another line that is long enough to go on below the first/The end\n pane: scrolled 0%, shows 22%\n");
    for (int i = 0; i < 20; i++) {
        n += (size_t)snprintf(want + n, sizeof want - n, "  text Row %d\n", i);
        m += (size_t)snprintf(states + m, sizeof states - m, "  text Row %d:\n", i);
    }
    snprintf(want + n, sizeof want - n, "  button Inside\n button Open\n");
    snprintf(states + m, sizeof states - m, "  button Inside: can be pressed\n button Open: can be pressed\n");
    show_lines("what a screen reader finds", read_aloud(), want);
    show_lines("what the elements say", ask_window(), states);
    use_elements();
}

void page_roles(void) {
    show_lines("what a screen reader finds", read_aloud(),
        "window Replay\n group Main\n  link Home\n  menuitem File - Opens a menu\n tabs\n  tab One\n  tab Two\n checkbox Some of them\n radio Radio\n table Numbers\n"
        "  data\n   header Column 0\n   header Column 1\n  data\n   data 10\n   data 11\n  data\n   data 20\n   data 21\n text Section\n status All saved\n");
    show_lines("what the elements say", ask_window(),
        " group Main:\n  link Home: can be pressed\n  menuitem File: can be pressed open 0\n tabs:\n  tab One: can be pressed selected 1\n  tab Two: can be pressed selected 0\n"
        " checkbox Some of them: checked 2\n radio Radio: can be pressed selected 1\n table Numbers: 3 x 2\n  data: is a row\n   header Column 0: in 0,0\n   header Column 1: in 0,1\n"
        "  data: is a row\n   data 10: is a cell in 1,0\n   data 11: is a cell in 1,1\n  data: is a row\n   data 20: is a cell in 2,0\n   data 21: is a cell in 2,1\n"
        " text Section: is a heading level 2\n status All saved: is a status live 1\n");
    void *p = pattern(element("tabs/two"), UIA_SelectionItemPatternId);
    ((ISelectionItemProvider *)p)->lpVtbl->Select(p);
    same("selecting a tab", said(MAIN), "press tabs/two=1");
    p = pattern(element("nav/menu"), UIA_ExpandCollapsePatternId);
    ((IExpandCollapseProvider *)p)->lpVtbl->Expand(p);
    same("opening a menu", said(MAIN), "press nav/menu=1");
    ((IExpandCollapseProvider *)p)->lpVtbl->Collapse(p);
    same("closing it when it is closed", said(MAIN), "");
}

static BOOL is_true(IRawElementProviderFragment *f, int id) { VARIANT v = asked(f, id); return V_VT(&v) == VT_BOOL && V_BOOL(&v); }
static int whole(IRawElementProviderFragment *f, int id) { VARIANT v = asked(f, id); return V_VT(&v) == VT_I4 ? (int)V_I4(&v) : -1; }
/* The first element of an array, by its name. */
static const char *first_of(IRawElementProviderFragment *f, int id) {
    static char out[100];
    VARIANT v = asked(f, id), name;
    IUnknown *u = NULL;
    IRawElementProviderSimple *s = NULL;
    LONG at = 0;
    snprintf(out, sizeof out, "nothing");
    if (V_VT(&v) != (VT_ARRAY | VT_UNKNOWN) || SafeArrayGetElement(V_ARRAY(&v), &at, &u) != S_OK) return out;
    IUnknown_QueryInterface(u, &IID_IRawElementProviderSimple, (void **)&s);
    s->lpVtbl->GetPropertyValue(s, UIA_NamePropertyId, &name);
    char *t = V_VT(&name) == VT_BSTR ? bn_narrow(V_BSTR(&name), -1) : NULL;
    snprintf(out, sizeof out, "%s", t ? t : "");
    free(t);
    VariantClear(&name);
    VariantClear(&v);
    DROP(s);
    DROP(u);
    return out;
}
static IRawElementProviderFragment *numbered(uint64_t id) {
    IRawElementProviderFragment *f = NULL;
    IRawElementProviderSimple *s = bn_element_simple(bn_find(id)->provider);
    IUnknown_QueryInterface((IUnknown *)s, &IID_IRawElementProviderFragment, (void **)&f);
    s->lpVtbl->Release(s);
    return f;
}
static BnAccess of(uint8_t role, const char *label) {
    BnAccess a;
    memset(&a, 0, sizeof a);
    a.role = role;
    a.label.p = label;
    a.label.len = (uint32_t)strlen(label);
    return a;
}

/* A text with some parts, of which every second one is a link to the address of the same number. */
static void linked(uint64_t id, const char *const *parts) {
    uint32_t n = 0;
    while (parts[n]) n++;
    op(BN_OP_CONTENT, id);
    size_t at = open_part();
    put8(0); put32(0); put8(0); put8(1); put32(n);
    for (uint32_t i = 0; i < n; i++) {
        char address[40];
        snprintf(address, sizeof address, "https://example.org/%u", i);
        puts_(parts[i]); puts_(i % 2 ? address : "");
        put32(0); putf(16); put16(400); put8(0); putf(0); putf(0); put8(0); put8(0); put32(0); puts_("");
    }
    close_part(at);
}

static IRawElementProviderFragment *text_link(uint64_t id, int n) {
    IRawElementProviderFragment *at = step_to(numbered(id), NavigateDirection_FirstChild);
    while (at && --n > 0) at = step_to(at, NavigateDirection_NextSibling);
    return at;
}

static BOOL has_name(IRawElementProviderFragment *f) {
    VARIANT v = asked(f, UIA_NamePropertyId);
    BOOL has = V_VT(&v) == VT_BSTR;
    VariantClear(&v);
    return has;
}

/* The links in a text, which the arrow keys of a screen reader go to and Enter presses. */
void said_links(void) {
    static const char *const two[] = {"See the ", "manual", " or ", "ask", " us.", NULL}, *const changed[] = {"See the ", "book", " or ", "ask", " us.", NULL}, *const one[] = {"See the ", "book", NULL};
    begin();
    create(31, 0, 0, BN_KIND_TEXT, 0); frame(31, 10, 10, 300, 24); linked(31, two);
    create(32, 0, 31, BN_KIND_VIEW, 0); frame(32, 10, 40, 300, 24); wants(32, BN_WANTS_PRESS | BN_FOCUSABLE);
    BnAccess a = of(BN_ROLE_BUTTON, ""); access_of(32, &a);
    create(33, 32, 0, BN_KIND_TEXT, 0); frame(33, 0, 0, 300, 24); linked(33, two);
    create(34, 0, 32, BN_KIND_VIEW, 0); frame(34, 10, 70, 300, 24);
    a = of(BN_ROLE_CELL, ""); access_of(34, &a);
    create(35, 34, 0, BN_KIND_TEXT, 0); frame(35, 0, 0, 300, 24); linked(35, one);
    end();
    said(0);
    show_lines("the links in a text are elements in it, but not in a button", ask_window(),
        " text See the manual or ask us.:\n"
        "  link manual: can be pressed\n"
        "  link ask: can be pressed\n"
        " button See the manual or ask us.: can be pressed\n"
        " data See the book: is a cell\n"
        "  text See the book:\n"
        "   link book: can be pressed\n");
    IRawElementProviderFragment *ask = text_link(31, 2), *hit = NULL, *text = numbered(31);
    IInvokeProvider *press = pattern(ask, UIA_InvokePatternId);
    press->lpVtbl->Invoke(press);
    same("pressing one", said(MAIN), "link #31=https://example.org/3");
    struct UiaRect all, box;
    text->lpVtbl->get_BoundingRectangle(text, &all);
    ask->lpVtbl->get_BoundingRectangle(ask, &box);
    check("it lies in its text", box.left > all.left + 60 && box.width > 10 && box.left + box.width < all.left + all.width && box.top >= all.top && box.height > 10 && box.height <= all.height, "%g and %g of %g and %g", box.left, box.width, all.left, all.width);
    IRawElementProviderFragmentRoot *root = NULL;
    IUnknown_QueryInterface((IUnknown *)window_element, &IID_IRawElementProviderFragmentRoot, (void **)&root);
    root->lpVtbl->ElementProviderFromPoint(root, box.left + box.width / 2, box.top + box.height / 2, &hit);
    check("and is what is found there", hit == ask, "it is not");
    root->lpVtbl->ElementProviderFromPoint(root, all.left + 3, box.top + box.height / 2, &hit);
    check("beside it the text is", hit == text, "it is not");
    IRawElementProviderFragment *manual = text_link(31, 1);
    was_told();
    type(VK_TAB);
    said(0);
    same("Tab goes to the first one, and that is told", was_told(), "manual focus");
    root->lpVtbl->GetFocus(root, &hit);
    check("it has the focus then", hit == manual && is_true(manual, UIA_HasKeyboardFocusPropertyId) && !is_true(ask, UIA_HasKeyboardFocusPropertyId), "it has not");
    check("a screen reader can send it to another one", ask->lpVtbl->SetFocus(ask) == S_OK && is_true(ask, UIA_HasKeyboardFocusPropertyId), "it cannot");
    said(0);
    was_told();
    begin(); linked(31, changed); end();
    same("one that is called something else says so", was_told(), "See the book or ask us. name=See the book or ask us.; book name=book");
    begin(); linked(31, one); end();
    check("one that is gone is no element", strstr(was_told(), "window structure") && press->lpVtbl->Invoke(press) == BN_E_NOT_AVAILABLE && has_name(manual), "%s", told);
    begin(); op(BN_OP_REMOVE, 31); end();
    said(0);
    check("nor are those of a text that is gone", !has_name(manual) && step_to(manual, NavigateDirection_Parent) == NULL && !*said(MAIN), "%s", said_text);
    remove_all();
}

static const char *text_of(IRawElementProviderFragment *f, int id) {
    static char out[200];
    VARIANT v = asked(f, id);
    char *s = V_VT(&v) == VT_BSTR ? bn_narrow(V_BSTR(&v), -1) : NULL;
    snprintf(out, sizeof out, "%s", s ? s : "nothing");
    free(s);
    VariantClear(&v);
    return out;
}

/* A card that is read as one, a frame that is only there for the looks, and what has no pattern. */
static void said_whole(void) {
    begin();
    create(11, 0, 0, BN_KIND_VIEW, 0); create(12, 11, 0, BN_KIND_TEXT, 0); label(12, "Anna", NULL); create(13, 11, 12, BN_KIND_VIEW, 0); create(14, 13, 0, BN_KIND_TEXT, 0); label(14, "is here", NULL);
    BnAccess a = of(BN_ROLE_LIST, ""); access_of(13, &a);
    a = of(BN_ROLE_NONE, ""); a.one = 1; a.test_id.p = "card"; a.test_id.len = 4; a.description.p = "Since noon"; a.description.len = 10; access_of(11, &a);
    create(21, 0, 11, BN_KIND_VIEW, 0); create(22, 21, 0, BN_KIND_TEXT, 0); label(22, "Inside", NULL);
    a = of(BN_ROLE_GROUP, "Frame"); a.skipped = 1; access_of(21, &a);
    create(31, 0, 21, BN_KIND_VIEW, 0); wants(31, BN_WANTS_PRESS);
    a = of(BN_ROLE_BUTTON, "More"); a.popup = 1; a.current = 2; a.busy = 1; access_of(31, &a);
    create(32, 0, 31, BN_KIND_TEXT, 0); label(32, "3 left", NULL);
    a = of(BN_ROLE_NONE, ""); a.live = 2; access_of(32, &a);
    create(33, 0, 32, BN_KIND_VIEW, 0); wants(33, BN_FOCUSABLE | BN_WANTS_KEYS);
    a = of(BN_ROLE_SPIN_BUTTON, "Any"); a.ranged = 1; a.now = 5; a.min = 0; a.max = INFINITY; access_of(33, &a);
    end();
    said(0);
    show_lines("what is read as one, what is left out itself, and what speaks up", ask_window(),
        " group Anna is here:\n"
        " text Inside:\n"
        " button More: can be pressed\n"
        " text 3 left: live 2\n"
        " spinner Any: at 5 of 0 to 1.79769e+308\n");
    same("a name for tests", text_of(numbered(11), UIA_AutomationIdPropertyId), "card");
    same("more about it", text_of(numbered(11), 30159 /* UIA_FullDescriptionPropertyId */), "Since noon");
    same("what a press opens, and which one is meant", text_of(numbered(31), UIA_AriaPropertiesPropertyId), "busy=true;current=page;haspopup=menu");
    IRangeValueProvider *r = pattern(numbered(33), UIA_RangeValuePatternId);
    r->lpVtbl->SetValue(r, 6);
    same("a range without an end can be stepped through", said(MAIN), "key #33=ArrowUp|; key #33=ArrowUp| up");
    remove_all();
}

/* A slider that draws itself, a combobox whose list is somewhere else, a button that stays down. */
void said_more(void) {
    begin();
    for (uint64_t id = 11; id < 19; id++) { create(id, 0, id == 11 ? 0 : id - 1, BN_KIND_VIEW, 0); frame(id, 10, 10 + 40.0 * (double)(id - 11), 100, 30); }
    create(21, 17, 0, BN_KIND_VIEW, 0); create(22, 17, 21, BN_KIND_VIEW, 0); create(23, 17, 22, BN_KIND_VIEW, 0);
    frame(21, 0, 0, 50, 8); frame(22, 0, 10, 50, 8); frame(23, 0, 20, 50, 8);
    wants(11, BN_FOCUSABLE | BN_WANTS_KEYS);
    wants(16, BN_FOCUSABLE | BN_WANTS_KEYS);
    BnAccess a = of(BN_ROLE_SLIDER, "Volume");
    a.ranged = 1; a.now = 3; a.min = 1; a.max = 11; a.orientation = 2; a.described_by = 14;
    access_of(11, &a);
    a = of(BN_ROLE_BUTTON, "Bold"); a.pressed = 2;
    access_of(12, &a);
    a = of(BN_ROLE_METER, "Disk"); a.ranged = 1; a.now = 40; a.max = 100;
    access_of(13, &a);
    a = of(BN_ROLE_GROUP, "How loud it is");
    access_of(14, &a);
    a = of(BN_ROLE_TEXT_FIELD, "Mail"); a.required = 1; a.invalid = 1; a.read_only = 1; a.busy = 1; a.value.p = "x@"; a.value.len = 2;
    access_of(15, &a);
    a = of(BN_ROLE_COMBOBOX, "Fruit"); a.controls = 17; a.active = 22; a.expanded = 2;
    access_of(16, &a);
    a = of(BN_ROLE_LISTBOX, "Fruits");
    access_of(17, &a);
    a = of(BN_ROLE_SPIN_BUTTON, "Copies"); a.ranged = 1; a.now = 2; a.max = 9; a.position = 4; a.count = 9;
    access_of(18, &a);
    a = of(BN_ROLE_OPTION, "Apple"); access_of(21, &a);
    a = of(BN_ROLE_OPTION, "Pear"); access_of(22, &a);
    a = of(BN_ROLE_OPTION, "Plum"); access_of(23, &a);
    end();
    said(0);
    show_lines("what is said of views that draw themselves", ask_window(),
        " slider Volume: at 3 of 1 to 11\n"
        " button Bold: checked 1\n"
        " progress Disk: is a meter at 40 of 0 to 100\n"
        " group How loud it is:\n"
        " edit Mail: says x@ fixed\n"
        " combo Fruit: open 1\n"
        " list Fruits:\n"
        "  item Apple: selected 0\n"
        "  item Pear: selected 0\n"
        "  item Plum: selected 0\n"
        " spinner Copies: at 2 of 0 to 9\n");
    check("a slider that stands upright", whole(numbered(11), UIA_OrientationPropertyId) == 2, "it lies");
    same("what describes it", first_of(numbered(11), UIA_DescribedByPropertyId), "How loud it is");
    same("what a combobox opens", first_of(numbered(16), UIA_ControllerForPropertyId), "Fruits");
    check("a field that must be filled in and is not", is_true(numbered(15), UIA_IsRequiredForFormPropertyId) && !is_true(numbered(15), UIA_IsDataValidForFormPropertyId) && is_true(numbered(12), UIA_IsDataValidForFormPropertyId), "it says otherwise");
    check("the third of three", whole(numbered(23), UIA_PositionInSetPropertyId) == 3 && whole(numbered(23), UIA_SizeOfSetPropertyId) == 3, "it says %d of %d", whole(numbered(23), UIA_PositionInSetPropertyId), whole(numbered(23), UIA_SizeOfSetPropertyId));
    check("what the app says of that comes first", whole(numbered(18), UIA_PositionInSetPropertyId) == 4 && whole(numbered(18), UIA_SizeOfSetPropertyId) == 9, "it does not");

    IRangeValueProvider *r = pattern(numbered(11), UIA_RangeValuePatternId);
    r->lpVtbl->SetValue(r, 4);
    same("asked for more it gets a key, down and up", said(MAIN), "key #11=ArrowUp|; key #11=ArrowUp| up");
    r->lpVtbl->SetValue(r, 1);
    same("and for less", said(MAIN), "key #11=ArrowDown|; key #11=ArrowDown| up");
    r = pattern(numbered(13), UIA_RangeValuePatternId);
    BOOL fixed = FALSE;
    r->lpVtbl->get_IsReadOnly(r, &fixed);
    check("a meter cannot be set", fixed && r->lpVtbl->SetValue(r, 50) == BN_E_NOT_SUPPORTED && !*said(MAIN), "%s", said_text);

    was_told();
    begin(); op(BN_OP_FOCUS, 16); end();
    check("the option that a combobox is at has the focus", strstr(was_told(), "Pear focus") != NULL && is_true(numbered(22), UIA_HasKeyboardFocusPropertyId) && !is_true(numbered(16), UIA_HasKeyboardFocusPropertyId), "it has not");
    a = of(BN_ROLE_COMBOBOX, "Fruit"); a.controls = 17; a.active = 23; a.expanded = 2;
    begin(); access_of(16, &a); end();
    same("and the next one", was_told(), "Plum focus");
    begin(); op(BN_OP_REMOVE, 17); end();
    said(0);
    check("without its list it has it itself", is_true(numbered(16), UIA_HasKeyboardFocusPropertyId), "it has not");
    same("nor does it name what is gone", first_of(numbered(16), UIA_ControllerForPropertyId), "nothing");
    remove_all();
    said_whole();
}

/* The actions that an app offers under the names of the system's own gestures, and what a screen reader is made to do. */
void said_acts(void) {
    static uint8_t bytes[200];
    size_t n = 0;
    static const char *const names[] = {"increment", "decrement", "expand", "collapse", "activate", "polish"};
    for (size_t i = 0; i < ARRAYSIZE(names); i++) {
        uint32_t len = (uint32_t)strlen(names[i]);
        memcpy(bytes + n, &len, 4);
        memcpy(bytes + n + 4, names[i], len);
        n += 4 + len;
        memset(bytes + n, 0, 4); /* without a label */
        n += 4;
    }
    begin();
    create(31, 0, 0, BN_KIND_VIEW, 0); create(32, 0, 31, BN_KIND_VIEW, 0);
    frame(31, 10, 10, 100, 30); frame(32, 10, 50, 100, 30);
    BnAccess a = of(BN_ROLE_SLIDER, "Stars");
    a.ranged = 1; a.now = 3; a.max = 5; a.expanded = 1;
    a.n_actions = ARRAYSIZE(names); a.actions.p = bytes; a.actions.end = bytes + n;
    access_of(31, &a);
    a = of(BN_ROLE_STATUS, "Saved");
    access_of(32, &a);
    end();
    said(0);
    ask_window();
    double until = bn_now() + 300;
    char did[200] = "";
    Event e;
    IRangeValueProvider *r = pattern(numbered(31), UIA_RangeValuePatternId);
    IExpandCollapseProvider *x = pattern(numbered(31), UIA_ExpandCollapsePatternId);
    IInvokeProvider *i = pattern(numbered(31), UIA_InvokePatternId);
    check("what an app offers to do can be asked for", r && x && i, "%d %d %d", r != NULL, x != NULL, i != NULL);
    if (r && x && i) {
        r->lpVtbl->SetValue(r, 4); r->lpVtbl->SetValue(r, 2); x->lpVtbl->Expand(x); i->lpVtbl->Invoke(i);
        while (bn_now() < until) if (take_event(20, &e) && e.kind == BN_EV_ACTION) { strcat(did, e.text); strcat(did, e.id == 31 ? " " : "? "); }
        same("and the app hears of it by its name", did, "increment decrement expand activate ");
    }
    was_told();
    begin(); command(BN_OP_ANNOUNCE); put8(0); puts_("3 results"); command(BN_OP_ANNOUNCE); put8(1); puts_("Gone"); end();
    same("an app can have something said, at once or in its turn", was_told(), "window says 3 results (2); window says Gone (0)");
    begin(); op(BN_OP_READER_FOCUS, 32); end();
    same("and send a screen reader elsewhere", was_told(), "Saved focus");
    check("which then has the focus for it", is_true(numbered(32), UIA_HasKeyboardFocusPropertyId), "it has not");
    remove_all();
}

/* ---- a text that a view draws itself ---- */

static const char *part_of(ITextRangeProvider *r) {
    static char out[200];
    BSTR b = NULL;
    r->lpVtbl->GetText(r, -1, &b);
    char *t = b ? bn_narrow(b, -1) : NULL;
    snprintf(out, sizeof out, "%s", t ? t : "");
    for (char *c = out; *c; c++) if (*c == '\n') *c = '/';
    free(t);
    SysFreeString(b);
    return out;
}

static void drawn_text(uint64_t id, const char *text, uint64_t from, uint64_t to, uint64_t split) {
    op(BN_OP_ACCESS, id);
    put8(BN_ROLE_TEXT_FIELD); put32(0x100000);
    for (int i = 0; i < 4; i++) put8(0);
    puts_("Editor"); puts_(""); puts_("");
    puts_(text); put64(0); put64(from); put64(to);
    putf(0); putf(0); putf(1); putf(20);
    put32(2);
    put64(0); put64(split - 1); putf(10); putf(0); putf(100); putf(20);
    put64(split); put64(strlen(text)); putf(10); putf(20); putf(50); putf(20);
}

void said_drawn(void) {
    begin();
    create(1, 0, 0, BN_KIND_VIEW, 0); frame(1, 100, 100, 200, 100); wants(1, BN_WANTS_TEXT | BN_WANTS_KEYS | BN_FOCUSABLE | BN_WANTS_CONTEXT);
    drawn_text(1, "\xc3\xa4 word\nnext", 3, 7, 8);
    create(2, 0, 1, BN_KIND_VIEW, 0); frame(2, 100, 300, 50, 50); wants(2, BN_WANTS_PRESS); name(2, "Alone");
    end();
    said(0);
    read_names();
    IRawElementProviderFragment *f = numbered(1);
    ITextProvider *t = pattern(f, UIA_TextPatternId);
    check("an editor that draws itself can be read as a text", t != NULL, "it cannot");
    if (!t) return;
    SAFEARRAY *all = NULL;
    ITextRangeProvider *r = NULL;
    LONG at = 0;
    t->lpVtbl->GetSelection(t, &all);
    if (!all || SafeArrayGetElement(all, &at, &r) != S_OK) { check("what is selected in it", FALSE, "nothing"); return; }
    same("what is selected in it", part_of(r), "word");
    r->lpVtbl->ExpandToEnclosingUnit(r, TextUnit_Line);
    same("the line around that", part_of(r), "\xc3\xa4 word/");
    SAFEARRAY *boxes = NULL;
    r->lpVtbl->GetBoundingRectangles(r, &boxes);
    double box[4] = {0};
    LONG n = -1;
    if (boxes) SafeArrayGetUBound(boxes, 1, &n);
    for (LONG i = 0; i < 4 && i <= n; i++) SafeArrayGetElement(boxes, &i, &box[i]);
    POINT p = on_screen(110, 100);
    check("where that is on the screen", n == 3 && fabs(box[0] - p.x) < 2 && fabs(box[1] - p.y) < 2 && fabs(box[3] - 20 * bn_host.scale) < 2, "%ld: %g %g %g %g", n, box[0], box[1], box[2], box[3]);
    int moved = 0;
    r->lpVtbl->Move(r, TextUnit_Line, 1, &moved);
    same("and the next one", part_of(r), "next");
    r->lpVtbl->Select(r);
    same("a screen reader selects in it by asking the app", said(ONLY(BN_EV_SELECT)), "select #1=8,12");
    DROP(r);
    struct UiaPoint spot = {p.x + 2, p.y + 30 * bn_host.scale};
    t->lpVtbl->RangeFromPoint(t, spot, &r);
    r->lpVtbl->ExpandToEnclosingUnit(r, TextUnit_Word);
    same("the word at a place on the screen", part_of(r), "next");
    DROP(r);
    DROP(t);
    static const GUID second = {0xa0a839a9, 0x8da1, 0x4a82, {0x80, 0x6a, 0x8e, 0x0d, 0x44, 0xe7, 0x9f, 0x56}};
    typedef HRESULT (STDMETHODCALLTYPE *Shows)(void *me);
    struct { void **slots; } *menu = NULL;
    IUnknown_QueryInterface((IUnknown *)f, &second, (void **)&menu);
    check("an element can be asked for its menu", menu != NULL, "it cannot");
    if (menu) {
        Shows show;
        memcpy(&show, &menu->slots[7], sizeof show);
        show(menu);
        same("which the app opens", said(ONLY(BN_EV_CONTEXT)), "context #1=0,100");
        DROP(menu);
    }
    DROP(f);
    f = numbered(2);
    IUnknown_QueryInterface((IUnknown *)f, &second, (void **)&menu);
    if (menu) {
        Shows show;
        memcpy(&show, &menu->slots[7], sizeof show);
        check("one without a menu says so", show(menu) != S_OK && !*said(ONLY(BN_EV_CONTEXT)), "%s", said_text);
        DROP(menu);
    }
    DROP(f);
    remove_all();
}
