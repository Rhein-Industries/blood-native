// Ported from nsh crates/nsh-platform-macos/src/{chrome,tray,dock}.rs and crates/nsh-core/src/desktop/menu_icon.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Menus outside the window: those of the app in the menu bar, of its icon in the Dock, and of its icons
 * in the menu bar. What an item with a role does is AppKit's: it goes to whatever has the focus, which
 * also says whether it can be done now. The app hears only of its own items. */
#import "macos.h"

enum { MENU_SIDE = 16, TRAY_SIDE = 18 }; /* points of a picture in a menu, and in the menu bar */

/* ---- items ---- */

/* Hears of the items of one menu, and is kept by each of them. */
@interface BNChoice : NSObject {
@public
    NSString *tag, *id_;
}
- (void)chosen:(id)sender;
@end
@implementation BNChoice
- (void)chosen:(id)sender {
    (void)sender;
    NSMutableData *o = sys_event(BN_TELL_MENU_CHOSEN, tag);
    sys_put_text(o, id_);
    sys_put_text(o, @"");
    sys_tell(o);
}
- (BOOL)validateMenuItem:(NSMenuItem *)i { (void)i; return YES; }
@end

NSString *sys_action_of(NSString *role) {
    static NSDictionary *all;
    if (!all) all = @{@"about": @"orderFrontStandardAboutPanel:", @"hide": @"hide:", @"hideOthers": @"hideOtherApplications:", @"showAll": @"unhideAllApplications:", @"quit": @"terminate:",
                      @"undo": @"undo:", @"redo": @"redo:", @"cut": @"cut:", @"copy": @"copy:", @"paste": @"paste:", @"selectAll": @"selectAll:", @"minimize": @"performMiniaturize:",
                      @"zoom": @"performZoom:", @"toggleFullScreen": @"toggleFullScreen:", @"close": @"performClose:"};
    return all[role];
}

/* The character AppKit has for a key. */
static NSString *key_of(NSString *name) {
    static NSDictionary *all;
    if (!all) all = @{@"enter": @"\r", @"escape": @"\033", @"tab": @"\t", @"backspace": @"\177", @"space": @" "};
    static const struct { const char *name; unichar key; } keys[] = {{"up", NSUpArrowFunctionKey}, {"down", NSDownArrowFunctionKey}, {"left", NSLeftArrowFunctionKey}, {"right", NSRightArrowFunctionKey},
        {"insert", NSInsertFunctionKey}, {"delete", NSDeleteFunctionKey}, {"home", NSHomeFunctionKey}, {"end", NSEndFunctionKey}, {"pageup", NSPageUpFunctionKey}, {"pagedown", NSPageDownFunctionKey},
        {"print", NSPrintScreenFunctionKey}};
    if (all[name]) return all[name];
    unichar c = 0;
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if ([name isEqual:@(keys[i].name)]) c = keys[i].key;
    if (!c && name.length > 1 && [name hasPrefix:@"f"]) c = (unichar)(NSF1FunctionKey + [name substringFromIndex:1].integerValue - 1);
    return c ? [NSString stringWithCharacters:&c length:1] : name;
}

static NSEventModifierFlags flags_of(uint8_t mods) {
    return (mods & 1 ? NSEventModifierFlagControl : 0) | (mods & 2 ? NSEventModifierFlagOption : 0) | (mods & 4 ? NSEventModifierFlagShift : 0) | (mods & 8 ? NSEventModifierFlagCommand : 0);
}

static NSMenuItem *heading(NSString *label) {
#ifndef GNUSTEP
    if (@available(macOS 14.0, *)) return [NSMenuItem sectionHeaderWithTitle:label];
#endif
    return [[NSMenuItem alloc] initWithTitle:label action:NULL keyEquivalent:@""];
}

static void dress(NSMenuItem *i, NSString *icon, NSString *symbol, NSString *subtitle) {
    NSImage *picture = nil;
#ifndef GNUSTEP
    if (symbol.length) if (@available(macOS 11.0, *)) picture = [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil];
    if (subtitle.length) if (@available(macOS 14.4, *)) i.subtitle = subtitle;
#else
    (void)symbol, (void)subtitle;
#endif
    if (!picture) picture = sys_icon(icon, MENU_SIDE);
    if (!picture) return;
    i.image = picture;
    /* Newer systems hide pictures in menus unless an item asks for its own. The property is not in every SDK. */
    SEL shows = NSSelectorFromString(@"setPreferredImageVisibility:");
    if ([i respondsToSelector:shows]) [i setValue:@1 forKey:@"preferredImageVisibility"];
}

/* The items of a request, the top ones in `menu` and the others in menus of their own. */
static void fill(NSMenu *menu, NSString *tag, In *in) {
    NSMutableDictionary<NSNumber *, NSMenu *> *menus = [NSMutableDictionary dictionary];
    NSBundle *b = NSBundle.mainBundle;
    NSString *name = [b objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: [b objectForInfoDictionaryKey:@"CFBundleName"] ?: sys_app_name;
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) {
        enum { ACTION, SUBMENU, SEPARATOR, HEADING };
        uint32_t number = sys_u32(in), parent = sys_u32(in);
        uint8_t kind = sys_u8(in);
        NSString *label = sys_text(in), *id_ = sys_text(in), *role = sys_text(in);
        BOOL disabled = sys_u8(in) != 0;
        uint8_t check = sys_u8(in);
        sys_u8(in); /* one of a group: AppKit has the same mark for both */
        NSString *icon = sys_text(in), *symbol = sys_text(in), *subtitle = sys_text(in);
        uint8_t mods = sys_u8(in);
        NSString *key = sys_text(in);
        NSMenu *into = parent ? menus[@(parent)] : menu;
        if (!into) continue;
        /* About, Hide and Quit name the app, which only knows its name here. */
        if (role.length) label = [label stringByReplacingOccurrencesOfString:@"%{app}" withString:name];
        if (kind == SEPARATOR) { [into addItem:NSMenuItem.separatorItem]; continue; }
        if (kind == HEADING) { [into addItem:heading(label)]; continue; }
        NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:label action:NULL keyEquivalent:@""];
        if (kind == SUBMENU) {
            i.submenu = [[NSMenu alloc] initWithTitle:label];
            menus[@(number)] = i.submenu;
            /* AppKit enables what holds a menu, unless it has an action that nobody answers. */
            if (disabled) { i.submenu = nil; i.enabled = NO; }
        } else if (!disabled && role.length && sys_action_of(role)) {
            i.action = NSSelectorFromString(sys_action_of(role));
        } else if (!disabled && id_.length) {
            BNChoice *c = [BNChoice new];
            c->tag = tag;
            c->id_ = id_;
            i.target = c;
            i.action = @selector(chosen:);
            i.representedObject = c; /* an item does not keep its target */
        }
        if (key.length) {
            i.keyEquivalent = key_of(key);
            i.keyEquivalentModifierMask = flags_of(mods);
        }
        if (check) i.state = check == 2 ? NSControlStateValueOn : NSControlStateValueOff;
        dress(i, icon, symbol, subtitle);
        [into addItem:i];
    }
}

/* ---- the app's menus and the Dock's ---- */

/* The one with Minimize or Zoom, where AppKit adds the open windows. */
static NSMenu *window_menu(NSMenu *bar) {
    for (NSMenuItem *top in bar.itemArray) {
        for (NSMenuItem *i in top.submenu.itemArray) if (i.action && (sel_isEqual(i.action, @selector(performMiniaturize:)) || sel_isEqual(i.action, @selector(performZoom:)))) return top.submenu;
    }
    return nil;
}

static BOOL has_bar;

static void menu_bar(NSString *tag, In *in) {
    NSMenu *all = [[NSMenu alloc] initWithTitle:@""];
    fill(all, tag, in);
    /* A command at the top gets a menu of its own around it: the bar has only menus. */
    for (NSInteger n = all.numberOfItems - 1; n >= 0; n--) {
        NSMenuItem *i = [all itemAtIndex:n];
        if (i.submenu) continue;
        [all removeItemAtIndex:n];
        if (i.isSeparatorItem) continue;
        NSMenuItem *top = [[NSMenuItem alloc] initWithTitle:i.title action:NULL keyEquivalent:@""];
        top.submenu = [[NSMenu alloc] initWithTitle:i.title];
        [top.submenu addItem:i];
        [all insertItem:top atIndex:n];
    }
    has_bar = all.numberOfItems > 0;
    /* Without any the standard menus come back. */
    if (has_bar) bn_set_menu_bar(all, window_menu(all)); else bn_set_menu_bar(nil, nil);
    sys_done(tag);
}

static NSMenu *dock;
NSMenu *sys_dock_menu(void) { return dock; }

/* ---- icons in the menu bar ---- */

#ifndef GNUSTEP
@interface BNTray : NSObject <NSMenuDelegate> {
@public
    NSString *tag;
    NSStatusItem *item;
    NSMenu *menu;    /* what the app gave */
    NSMenu *context; /* stays empty: AppKit asks for it on Control and a click, and for VoiceOver */
    NSString *icon;
    BOOL takes_clicks, tells_opening, opening;
}
- (void)clicked:(id)sender;
@end

static NSMutableDictionary<NSString *, BNTray *> *trays;

/* AppKit lights the icon up and places the menu only if that is the item's own. */
static void open_menu(BNTray *t) {
    /* The app took it away meanwhile, or left nothing in its menu. */
    if (trays[t->tag] != t || !t->menu.numberOfItems) return;
    t->item.menu = t->menu;
    [t->item.button performClick:nil]; /* comes back when the menu is closed */
    if (t->takes_clicks || t->tells_opening) t->item.menu = nil;
}

/* The app may want to change the menu before it opens: it has its turn first, see sys_menus_settled. */
static void want_menu(BNTray *t) {
    /* An empty one may be filled by the app when it hears that it opens. */
    if (t->opening || (!t->menu.numberOfItems && !t->tells_opening)) return;
    if (!t->tells_opening) { sys_soon(^{ open_menu(t); }); return; }
    t->opening = YES;
    sys_tell(sys_event(BN_TELL_TRAY_OPENS, t->tag));
}

@implementation BNTray
- (void)clicked:(id)sender {
    (void)sender;
    NSEvent *e = NSApp.currentEvent;
    BOOL second = e.type == NSEventTypeRightMouseUp || e.type == NSEventTypeRightMouseDown || e.modifierFlags & NSEventModifierFlagControl;
    if (second || !takes_clicks) { want_menu(self); return; }
    NSMutableData *o = sys_event(BN_TELL_TRAY_CLICKED, tag);
    /* The window of its button is as large as the icon and its text. */
    NSWindow *w = item.button.window;
    sys_put_u8(o, w != nil);
    if (w) sys_put_rect(o, sys_from_top(w.frame));
    sys_tell(o);
}
- (void)menuNeedsUpdate:(NSMenu *)m { if (m == context) want_menu(self); }
@end

static void set_title(NSStatusBarButton *b, NSString *plain, In *in) {
    BOOL left = sys_u8(in) != 0, colored = NO;
    NSMutableAttributedString *all = [NSMutableAttributedString new];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) {
        NSString *s = sys_text(in);
        /* Black is what a text with attributes has by itself, whatever the menu bar looks like. */
        NSColor *c = NSColor.labelColor;
        if (sys_u8(in)) {
            uint32_t x = sys_u32(in);
            c = [NSColor colorWithSRGBRed:(x >> 24) / 255.0 green:(x >> 16 & 255) / 255.0 blue:(x >> 8 & 255) / 255.0 alpha:(x & 255) / 255.0];
            colored = YES;
        }
        [all appendAttributedString:[[NSAttributedString alloc] initWithString:s attributes:@{NSFontAttributeName: [NSFont menuBarFontOfSize:0], NSForegroundColorAttributeName: c}]];
    }
    /* AppKit dims a plain one together with the menu bar. */
    if (colored) b.attributedTitle = all; else b.title = plain;
    b.imagePosition = !plain.length ? NSImageOnly : left ? NSImageRight : NSImageLeft;
}

static void set_tray(NSString *tag, In *in) {
    NSString *icon = sys_text(in), *tooltip = sys_text(in), *title = sys_text(in);
    BOOL takes_clicks = sys_u8(in) != 0, tells_opening = sys_u8(in) != 0;
    if (!trays) trays = [NSMutableDictionary dictionary];
    BNTray *t = trays[tag];
    NSImage *picture = icon.length ? sys_icon(icon, TRAY_SIDE) : [NSApp.applicationIconImage copy];
    if (!picture && icon.length) if (@available(macOS 11.0, *)) picture = [NSImage imageWithSystemSymbolName:icon accessibilityDescription:nil];
    /* One with nothing to see could not be clicked. */
    if (!picture) { sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"“%@” is no picture that can be read, nor the name of a symbol", icon]); return; }
    if (!icon.length) picture.size = NSMakeSize(TRAY_SIDE, TRAY_SIDE);
    if (!t) {
        t = [BNTray new];
        t->tag = tag;
        t->item = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
        t->menu = [[NSMenu alloc] initWithTitle:@""];
        t->context = [[NSMenu alloc] initWithTitle:@""];
        t->context.delegate = t;
        trays[tag] = t;
    }
    t->takes_clicks = takes_clicks;
    t->tells_opening = tells_opening;
    /* The same menu with other items: one that is open changes, and a click in it still finds its item. */
    [t->menu removeAllItems];
    fill(t->menu, tag, in);
    NSStatusBarButton *b = t->item.button;
    BOOL own = takes_clicks || tells_opening;
    t->item.menu = own || !t->menu.numberOfItems ? nil : t->menu;
    b.menu = own && (t->menu.numberOfItems || tells_opening) ? t->context : nil;
    b.target = own ? t : nil;
    b.action = own ? @selector(clicked:) : NULL;
    [b sendActionOn:NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp];
    b.image = picture;
    b.toolTip = tooltip.length ? tooltip : sys_app_name;
    /* A picture alone says nothing to VoiceOver. */
    b.accessibilityLabel = b.toolTip;
    set_title(b, title, in);
    sys_done(tag);
}

static void drop_tray(NSString *tag) {
    BNTray *t = trays[tag];
    if (!t) return;
    [NSStatusBar.systemStatusBar removeStatusItem:t->item];
    [trays removeObjectForKey:tag];
}
#endif

/* The app has worked off what it was told, so the menus are as it wants them. */
void sys_menus_settled(void) {
#ifndef GNUSTEP
    for (BNTray *t in trays.allValues) {
        if (!t->opening) continue;
        sys_soon(^{ if (t->opening) { t->opening = NO; open_menu(t); } });
    }
#endif
}

void sys_menus_stop(void) {
#ifndef GNUSTEP
    for (NSString *tag in trays.allKeys) drop_tray(tag);
#endif
    if (has_bar) bn_set_menu_bar(nil, nil);
    has_bar = NO;
    dock = nil;
}

void sys_menus(uint8_t kind, NSString *tag, In *in) {
    switch (kind) {
    case BN_ASK_MENU_BAR: menu_bar(tag, in); break;
    case BN_ASK_DOCK_MENU:
        dock = [[NSMenu alloc] initWithTitle:@""];
        fill(dock, tag, in);
        if (!dock.numberOfItems) dock = nil;
        sys_done(tag);
        break;
#ifndef GNUSTEP
    case BN_ASK_TRAY: set_tray(tag, in); break;
    case BN_ASK_NO_TRAY: drop_tray(tag); sys_done(tag); break;
#else
    default: sys_none(tag, @"icons in its menu bar"); break;
#endif
    }
}
