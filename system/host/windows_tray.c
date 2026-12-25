/* Ported from nsh crates/nsh-platform-windows/src/{tray,chrome}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * Icons beside the clock, and their menus. */
#include "windows_host.h"
#include <shlwapi.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t number, parent;
    uint8_t kind, checked; /* 0 without a mark, 1 off, 2 on */
    WCHAR *label, *icon;
    char *id, *role, *key;
    BOOL disabled, radio;
    uint8_t mods;
} Entry;
enum { ACTION, SUBMENU, SEPARATOR, HEADING };

/* A menu, kept as long as it is open even if the icon has another one by now. */
typedef struct {
    int users;
    uint32_t count;
    Entry *all;
} Entries;

typedef struct Icon {
    struct Icon *next;
    UINT number;
    char *tag;
    WCHAR *picture, *tip;
    BOOL clicks, opening; /* takes clicks, tells of opening */
    HICON icon;
    BOOL own; /* the icon was made here */
    int side; /* what it was made for */
    BOOL there;
    Entries *menu;
    BOOL asked; /* the app may change the menu before it opens */
    POINT at;
} Icon;

static Icon *icons;
static UINT last_number;
static BOOL is_open;
enum { MOST_RETRIES = 60 };
static int retries; /* since the taskbar last took an icon */
static UINT open_number; /* the icon whose menu that is */

/* --- Menus --- */

static Entries *in_menu(In *in) {
    Entries *m = alloc(sizeof *m);
    m->users = 1;
    for (uint32_t left = in_u32(in); left > 0 && in->at < in->end; left--) {
        m->all = realloc(m->all, (m->count + 1) * sizeof *m->all);
        if (!m->all) abort();
        Entry *e = &m->all[m->count++];
        e->number = in_u32(in);
        e->parent = in_u32(in);
        e->kind = in_u8(in);
        e->label = in_wide(in);
        e->id = in_text(in);
        e->role = in_text(in);
        e->disabled = in_u8(in);
        e->checked = in_u8(in);
        e->radio = in_u8(in);
        e->icon = in_wide(in);
        /* A symbol of Apple's, and a second line, which a menu of Windows has no place for. */
        free(in_text(in)), free(in_text(in));
        e->mods = in_u8(in);
        e->key = in_text(in);
    }
    return m;
}

static void drop_menu(Entries *m) {
    if (!m || --m->users) return;
    for (uint32_t i = 0; i < m->count; i++) {
        Entry *e = &m->all[i];
        free(e->label), free(e->icon), free(e->id), free(e->role), free(e->key);
    }
    free(m->all);
    free(m);
}

/* `&` marks the letter that chooses an entry, a tab parts the keys from the label. */
static WCHAR *label_of(const Entry *e) {
    WCHAR *s = alloc((wcslen(e->label) * 2 + 1) * sizeof *s), *keys = keys_label(e->mods, e->key), *at = s;
    for (const WCHAR *c = e->label; *c; c++) {
        if (*c == L'&') *at++ = L'&';
        *at++ = *c == L'\t' ? L' ' : *c;
    }
    WCHAR *all = *keys ? joined(s, L"\t", keys, NULL) : copy_wide(s);
    free(s), free(keys);
    return all;
}

/* The entries in the one with the number `parent`. Windows knows each by its place among all, from 1 on. */
static HMENU build(const Entries *m, uint32_t parent, int side, int deep) {
    HMENU menu = CreatePopupMenu();
    MENUINFO look = {.cbSize = sizeof look, .fMask = MIM_STYLE, .dwStyle = MNS_CHECKORBMP};
    SetMenuInfo(menu, &look);
    for (uint32_t i = 0; i < m->count; i++) {
        const Entry *e = &m->all[i];
        MENUITEMINFOW item = {.cbSize = sizeof item, .fMask = MIIM_FTYPE | MIIM_ID | MIIM_STATE, .wID = i + 1};
        Picture p;
        if (e->parent != parent || (e->number == parent && parent)) continue;
        WCHAR *label = label_of(e);
        if (e->kind == SEPARATOR) item.fType = MFT_SEPARATOR;
        else {
            item.fMask |= MIIM_STRING;
            item.dwTypeData = label;
        }
        if (e->radio) item.fType |= MFT_RADIOCHECK;
        if (e->checked == 2) item.fState |= MFS_CHECKED;
        if (e->disabled || e->kind == HEADING) item.fState |= MFS_DISABLED;
        if (e->kind == SUBMENU && deep < 20) {
            item.fMask |= MIIM_SUBMENU;
            item.hSubMenu = build(m, e->number, side, deep + 1);
        }
        if (*e->icon && picture_of(e->icon, NULL, 0, side, TRUE, &p)) {
            item.fMask |= MIIM_BITMAP;
            item.hbmpItem = bitmap_of(&p);
            free(p.bits);
        }
        InsertMenuItemW(menu, (UINT)GetMenuItemCount(menu), TRUE, &item);
        free(label);
    }
    return menu;
}

/* DestroyMenu leaves the pictures alone. */
static void drop_pictures(HMENU menu) {
    for (int i = GetMenuItemCount(menu) - 1; i >= 0; i--) {
        MENUITEMINFOW item = {.cbSize = sizeof item, .fMask = MIIM_BITMAP | MIIM_SUBMENU};
        if (!GetMenuItemInfoW(menu, (UINT)i, TRUE, &item)) continue;
        if (item.hSubMenu) drop_pictures(item.hSubMenu);
        if (item.hbmpItem) DeleteObject(item.hbmpItem);
    }
}

/* --- The icon --- */

/* Of the taskbar, as an icon belongs to that and not to the window. */
static UINT bar_dpi(void) {
    HWND bar = FindWindowW(L"Shell_TrayWnd", NULL);
    return bar ? GetDpiForWindow(bar) : GetDpiForSystem();
}

static int icon_side(void) { return max(GetSystemMetricsForDpi(SM_CXSMICON, bar_dpi()), 16); }

static NOTIFYICONDATAW data_of(const Icon *i) {
    NOTIFYICONDATAW d;
    memset(&d, 0, sizeof d);
    d.cbSize = sizeof d;
    d.hWnd = helper;
    d.uID = i->number;
    return d;
}

/* The icon of a picture file, or NULL. */
static HICON read_icon(const WCHAR *path, int side) {
    Picture p;
    size_t n = wcslen(path);
    if (n > 4 && _wcsicmp(path + n - 4, L".ico") == 0) return LoadImageW(NULL, path, IMAGE_ICON, side, side, LR_LOADFROMFILE);
    if (!n || !picture_of(path, NULL, 0, side, FALSE, &p)) return NULL;
    HICON icon = icon_of(&p);
    free(p.bits);
    return icon;
}

static void load_picture(Icon *i) {
    HICON was = i->own ? i->icon : NULL;
    int side = i->side = icon_side();
    i->own = TRUE;
    i->icon = read_icon(i->picture, side);
    if (!i->icon) {
        /* The app's own, from the program or from its window. */
        i->own = FALSE;
        i->icon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1));
        if (!i->icon && bn_window()) i->icon = (HICON)SendMessageW(bn_window(), WM_GETICON, ICON_SMALL, 0);
        if (!i->icon) i->icon = LoadIconW(NULL, IDI_APPLICATION);
    }
    if (was) DestroyIcon(was);
}

static void show(Icon *i) {
    NOTIFYICONDATAW d = data_of(i);
    d.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    d.uCallbackMessage = MSG_TRAY;
    d.hIcon = i->icon;
    const WCHAR *tip = *i->tip ? i->tip : app_name;
    wcsncpy(d.szTip, tip, ARRAYSIZE(d.szTip) - 1);
    /* Not half of a letter at the end. */
    size_t n = wcslen(d.szTip);
    if (n && (d.szTip[n - 1] & 0xfc00) == 0xd800) d.szTip[n - 1] = 0;
    if (i->there && Shell_NotifyIconW(NIM_MODIFY, &d)) return;
    i->there = Shell_NotifyIconW(NIM_ADD, &d);
    if (i->there) {
        retries = 0;
        d.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &d);
    } else i->there = Shell_NotifyIconW(NIM_MODIFY, &d); /* it was busy, and the icon is there from before */
    /* While the user logs in the taskbar often has no time, and says nothing once it has. */
    if (!i->there && retries < MOST_RETRIES) SetTimer(helper, TIMER_TRAY, 1000, NULL);
}

static void remove_icon(Icon *i) {
    NOTIFYICONDATAW d = data_of(i);
    if (is_open && open_number == i->number) EndMenu();
    if (i->there) Shell_NotifyIconW(NIM_DELETE, &d);
    for (Icon **at = &icons; *at; at = &(*at)->next) if (*at == i) { *at = i->next; break; }
    if (i->own && i->icon) DestroyIcon(i->icon);
    drop_menu(i->menu);
    free(i->tag), free(i->picture), free(i->tip);
    free(i);
}

static Icon *numbered(UINT number) {
    Icon *i = icons;
    while (i && i->number != number) i = i->next;
    return i;
}

void tray_ask(uint8_t kind, const char *tag, In *in) {
    Icon *i = icons;
    while (i && strcmp(i->tag, tag) != 0) i = i->next;
    if (kind == BN_ASK_NO_TRAY) {
        if (i) remove_icon(i);
        done(tag);
        return;
    }
    WCHAR *picture = in_wide(in), *tip = in_wide(in), *title = in_wide(in);
    BOOL fresh = !i || wcscmp(i->picture, picture) != 0;
    /* A file that was named and cannot be read is told, and the icon stays as it was. */
    if (fresh && *picture && !PathIsRelativeW(picture)) {
        HICON read = read_icon(picture, icon_side());
        if (!read) {
            failed(tag, BN_NO_MISSING, "the picture of the tray icon cannot be read");
            free(picture), free(tip), free(title);
            return;
        }
        DestroyIcon(read);
    }
    if (!i) {
        i = alloc(sizeof *i);
        i->number = ++last_number;
        i->tag = copy_text(tag);
        i->next = icons;
        icons = i;
    }
    free(i->picture), free(i->tip);
    i->picture = picture;
    /* There is no room for a title beside the icon, so it is read here. */
    i->tip = *tip ? copy_wide(tip) : copy_wide(title);
    free(tip), free(title);
    i->clicks = in_u8(in);
    i->opening = in_u8(in);
    drop_menu(i->menu);
    i->menu = in_menu(in);
    if (fresh) load_picture(i);
    show(i);
    /* With no taskbar now it comes with the next one. */
    if (i->there) done(tag);
    else failed(tag, BN_NO_UNAVAILABLE, "there is no taskbar that takes icons");
}

/* --- What the user does --- */

static void clicked(Icon *i, POINT at) {
    NOTIFYICONIDENTIFIER who = {.cbSize = sizeof who, .hWnd = helper, .uID = i->number};
    RECT r;
    double place[4];
    /* Without the icon's own place that of the pointer. */
    if (FAILED(Shell_NotifyIconGetRect(&who, &r))) SetRect(&r, at.x, at.y, at.x, at.y);
    to_points(&r, place);
    Out o = event(BN_TELL_TRAY_CLICKED, i->tag);
    out_u8(&o, 1);
    out_rect(&o, place);
    tell(&o);
}

void tray_message(WPARAM w, LPARAM l) {
    Icon *i = numbered(HIWORD(l));
    UINT what = LOWORD(l);
    BOOL primary = what == NIN_SELECT || what == NIN_KEYSELECT;
    if (!i || (!primary && what != WM_CONTEXTMENU)) return;
    POINT at = {(short)LOWORD(w), (short)HIWORD(w)};
    /* The app may bring its window to the front now, as the user did this. */
    if (primary && i->clicks) { clicked(i, at); return; }
    if ((!i->menu->count && !i->opening) || i->asked || is_open) return;
    i->at = at;
    if (!i->opening) { tray_menu(i->number); return; }
    i->asked = TRUE;
    Out o = event(BN_TELL_TRAY_OPENS, i->tag);
    tell(&o); /* tray_settled goes on */
}

void tray_settled(void) {
    /* This is the app's turn, and a menu would hold it up. */
    for (Icon *i = icons; i; i = i->next) if (i->asked) PostMessageW(helper, MSG_MENU, i->number, 0);
}

void tray_menu(UINT number) {
    Icon *i = numbered(number);
    if (!i || is_open) return;
    i->asked = FALSE;
    Entries *m = i->menu;
    if (!m->count) return;
    m->users++;
    char *tag = copy_text(i->tag);
    HMENU menu = build(m, 0, GetSystemMetricsForDpi(SM_CXSMICON, bar_dpi()), 0);
    is_open = TRUE;
    open_number = number;
    /* Otherwise it stays when the user clicks elsewhere. */
    SetForegroundWindow(helper);
    int chosen = (int)TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | (GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : 0u), i->at.x, i->at.y, helper, NULL);
    is_open = FALSE;
    /* As Windows wants it, or the next one closes at once. The icon may have gone meanwhile. */
    PostMessageW(helper, WM_NULL, 0, 0);
    drop_pictures(menu);
    DestroyMenu(menu);
    if (chosen > 0 && (uint32_t)chosen <= m->count) {
        const Entry *e = &m->all[chosen - 1];
        Out o = event(BN_TELL_MENU_CHOSEN, tag);
        out_text(&o, e->id);
        out_text(&o, e->role);
        tell(&o);
    }
    drop_menu(m);
    free(tag);
}

void tray_retry(void) {
    retries++;
    for (Icon *i = icons; i; i = i->next) if (!i->there) show(i);
}

void tray_again(void) {
    retries = 0;
    for (Icon *i = icons; i; i = i->next) {
        i->there = FALSE;
        show(i);
    }
}

void tray_colors(void) {
    for (Icon *i = icons; i; i = i->next) {
        size_t n = wcslen(i->picture);
        if (i->side == icon_side() && (n < 4 || _wcsicmp(i->picture + n - 4, L".svg") != 0)) continue;
        load_picture(i);
        show(i);
    }
}

void tray_stop(void) {
    while (icons) remove_icon(icons);
}
