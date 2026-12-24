// Ported from nsh crates/nsh-platform-macos/src/access.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What VoiceOver and other assistive tools see. A node that only groups others is passed over; a
 * button, a link or a tab is one element, named by the text inside it. AppKit's own fields and
 * controls speak for themselves and get only the name the app gives them. */
#import "appkit_host.h"

static BOOL plain(uint8_t role) { return role == BN_ROLE_NONE; }
static BOOL folds(BNView *v) {
    uint8_t r = v->access.role;
    return r == BN_ROLE_BUTTON || r == BN_ROLE_LINK || r == BN_ROLE_CHECKBOX || r == BN_ROLE_SWITCH || r == BN_ROLE_RADIO || r == BN_ROLE_TAB || r == BN_ROLE_MENU_ITEM
        || r == BN_ROLE_MENU_ITEM_CHECKBOX || r == BN_ROLE_MENU_ITEM_RADIO || r == BN_ROLE_OPTION || r == BN_ROLE_HEADING || (plain(r) && v->wants & BN_WANTS_PRESS);
}

/* The text in a node, in the order in which it is read. */
static void collect_text(BNView *v, NSMutableArray *out) {
    if (v.isHidden || v->access.hidden) return;
    if (v->access_label.length) { [out addObject:v->access_label]; return; }
    if (v->text) [out addObject:v->text->plain];
    for (BNView *c in bn_children(v)) collect_text(c, out);
}

static NSString *name_of(BNView *v) {
    if (v->access_label.length) return v->access_label;
    if (!folds(v)) return nil;
    NSMutableArray *parts = [NSMutableArray array];
    collect_text(v, parts);
    return parts.count ? [parts componentsJoinedByString:@" "] : nil;
}

void bn_view_flush_access(BNView *v) {
#ifndef GNUSTEP
    NSView *to = v->edit ?: v->kind == BN_KIND_CONTROL ? v->inner : nil;
    if (!to) return;
    if (v->access_label.length) to.accessibilityLabel = v->access_label;
    if (v->access_hint.length) to.accessibilityHelp = v->access_hint;
    if (v->access_value.length) to.accessibilityValueDescription = v->access_value;
    to.accessibilityHidden = v->access.hidden;
#else
    (void)v;
#endif
}

void bn_view_set_access(BNView *v, BnAccess a) {
    NSString *label = bn_string(a.label), *value = bn_string(a.value);
    BOOL new_name = v->access_label && ![label isEqual:v->access_label];
    BOOL new_value = ![value isEqual:v->access_value ?: @""] || a.checked != v->access.checked;
    v->access = a;
    /* The bytes behind these are gone with the buffer. */
    v->access.label = v->access.hint = v->access.value = (BnStr){"", 0};
    v->access_label = label;
    v->access_hint = bn_string(a.hint);
    v->access_value = value;
    bn_view_flush_access(v);
    if (!v->shown) return;
    if (new_value) NSAccessibilityPostNotification(v, NSAccessibilityValueChangedNotification);
    if (new_name) NSAccessibilityPostNotification(v, NSAccessibilityTitleChangedNotification);
}

/* ---- messages that are read out when they change ---- */

static NSMutableOrderedSet<BNView *> *news;

void bn_text_changed(BNView *v) {
    for (; v; v = bn_parent(v)) {
        if (v->access.role != BN_ROLE_STATUS && v->access.role != BN_ROLE_ALERT) continue;
        if (!news) news = [NSMutableOrderedSet orderedSet];
        [news addObject:v];
        return;
    }
}

void bn_read_out(void) {
    for (BNView *v in news) {
        if (!v.window) continue;
        NSMutableArray *parts = [NSMutableArray array];
        collect_text(v, parts);
        if (!parts.count) continue;
        NSAccessibilityPriorityLevel level = v->access.role == BN_ROLE_ALERT ? NSAccessibilityPriorityHigh : NSAccessibilityPriorityMedium;
        NSAccessibilityPostNotificationWithUserInfo(NSApp.mainWindow ?: v.window, NSAccessibilityAnnouncementRequestedNotification,
            @{NSAccessibilityAnnouncementKey: [parts componentsJoinedByString:@" "], NSAccessibilityPriorityKey: @(level)});
    }
    [news removeAllObjects];
}

/* ---- one element ---- */

typedef struct { __unsafe_unretained NSAccessibilityRole role; __unsafe_unretained NSAccessibilitySubrole subrole; } Kind;

static Kind kind_of(BNView *v) {
    switch (v->access.role) {
    case BN_ROLE_BUTTON: return (Kind){NSAccessibilityButtonRole, nil};
    case BN_ROLE_LINK: return (Kind){NSAccessibilityLinkRole, nil};
    case BN_ROLE_CHECKBOX: return (Kind){NSAccessibilityCheckBoxRole, nil};
    case BN_ROLE_SWITCH: return (Kind){NSAccessibilityCheckBoxRole, NSAccessibilitySwitchSubrole};
    case BN_ROLE_RADIO: return (Kind){NSAccessibilityRadioButtonRole, nil};
    case BN_ROLE_RADIO_GROUP: return (Kind){NSAccessibilityRadioGroupRole, nil};
    case BN_ROLE_SLIDER: return (Kind){NSAccessibilitySliderRole, nil};
    case BN_ROLE_PROGRESS: return (Kind){NSAccessibilityProgressIndicatorRole, nil};
    case BN_ROLE_TEXT_FIELD: return (Kind){NSAccessibilityTextFieldRole, nil};
    case BN_ROLE_SEARCH: return (Kind){NSAccessibilityGroupRole, @"AXLandmarkSearch"};
    case BN_ROLE_IMAGE: case BN_ROLE_FIGURE: return (Kind){NSAccessibilityImageRole, nil};
    case BN_ROLE_HEADING: return (Kind){@"AXHeading", nil};
    case BN_ROLE_LIST: case BN_ROLE_LISTBOX: case BN_ROLE_TREE: return (Kind){NSAccessibilityListRole, NSAccessibilityContentListSubrole};
    case BN_ROLE_OPTION: case BN_ROLE_TREE_ITEM: return (Kind){NSAccessibilityStaticTextRole, nil};
    case BN_ROLE_COMBOBOX: return (Kind){NSAccessibilityComboBoxRole, nil};
    case BN_ROLE_MENU: return (Kind){NSAccessibilityMenuRole, nil};
    case BN_ROLE_MENU_BAR: return (Kind){NSAccessibilityMenuBarRole, nil};
    case BN_ROLE_MENU_ITEM: case BN_ROLE_MENU_ITEM_CHECKBOX: case BN_ROLE_MENU_ITEM_RADIO: return (Kind){NSAccessibilityMenuItemRole, nil};
    case BN_ROLE_TAB: return (Kind){NSAccessibilityRadioButtonRole, NSAccessibilityTabButtonSubrole};
    case BN_ROLE_TAB_LIST: return (Kind){NSAccessibilityTabGroupRole, nil};
    case BN_ROLE_TAB_PANEL: return (Kind){NSAccessibilityGroupRole, @"AXTabPanel"};
    case BN_ROLE_DIALOG: return (Kind){NSAccessibilityGroupRole, @"AXApplicationDialog"};
    case BN_ROLE_ALERT_DIALOG: return (Kind){NSAccessibilityGroupRole, @"AXApplicationAlertDialog"};
    case BN_ROLE_TOOLTIP: return (Kind){NSAccessibilityHelpTagRole, nil};
    case BN_ROLE_STATUS: return (Kind){NSAccessibilityGroupRole, @"AXApplicationStatus"};
    case BN_ROLE_ALERT: return (Kind){NSAccessibilityGroupRole, @"AXApplicationAlert"};
    case BN_ROLE_TABLE: case BN_ROLE_GRID: return (Kind){NSAccessibilityTableRole, nil};
    case BN_ROLE_ROW: return (Kind){NSAccessibilityRowRole, nil};
    case BN_ROLE_CELL: case BN_ROLE_COLUMN_HEADER: case BN_ROLE_ROW_HEADER: return (Kind){NSAccessibilityCellRole, nil};
    case BN_ROLE_TOOLBAR: return (Kind){NSAccessibilityToolbarRole, nil};
    case BN_ROLE_SEPARATOR: return (Kind){NSAccessibilitySplitterRole, nil};
    case BN_ROLE_REGION: return (Kind){NSAccessibilityGroupRole, @"AXLandmarkRegion"};
    case BN_ROLE_NAVIGATION: return (Kind){NSAccessibilityGroupRole, @"AXLandmarkNavigation"};
    case BN_ROLE_LIST_ITEM: case BN_ROLE_GROUP: case BN_ROLE_FORM: case BN_ROLE_DOCUMENT: case BN_ROLE_CODE: return (Kind){NSAccessibilityGroupRole, nil};
    default: break;
    }
    if (v->text) return (Kind){NSAccessibilityStaticTextRole, nil};
    if (v->kind == BN_KIND_IMAGE) return (Kind){NSAccessibilityImageRole, nil};
    if (v->kind == BN_KIND_SCROLL) return (Kind){NSAccessibilityScrollAreaRole, nil};
    if (v->wants & BN_WANTS_PRESS) return (Kind){NSAccessibilityButtonRole, nil};
    return (Kind){NSAccessibilityGroupRole, nil};
}

@implementation BNView (Access)
- (BOOL)isAccessibilityElement {
    if (self == bn_stage || access.hidden || edit || kind == BN_KIND_CONTROL) return NO;
    if (!plain(access.role) || text || wants & BN_WANTS_PRESS) return YES;
    /* A picture without a name is decoration. */
    return access_label.length > 0;
}
- (NSAccessibilityRole)accessibilityRole { return kind_of(self).role; }
- (NSAccessibilitySubrole)accessibilitySubrole { return kind_of(self).subrole; }
- (NSString *)accessibilityRoleDescription { Kind k = kind_of(self); return NSAccessibilityRoleDescription(k.role, k.subrole); }
- (NSString *)accessibilityLabel { return name_of(self); }
- (NSString *)accessibilityHelp { return access_hint.length ? access_hint : nil; }
- (id)accessibilityValue {
    if (access.checked) return access.checked == 3 ? @2 : @(access.checked == 2);
    if (access.role == BN_ROLE_RADIO || access.role == BN_ROLE_TAB) return @(access.selected == 2);
    if (access.role == BN_ROLE_HEADING) return @(MAX(access.level, 1));
    if (access_value.length) return access_value;
    if ([self.accessibilityRole isEqual:NSAccessibilityStaticTextRole]) return text ? text->plain : name_of(self);
    return nil;
}
- (BOOL)isAccessibilityEnabled { return !access.disabled && bn_enabled(self); }
- (BOOL)isAccessibilitySelected { return access.selected == 2; }
- (BOOL)isAccessibilityExpanded { return access.expanded == 2; }
- (NSInteger)accessibilityDisclosureLevel { return access.level ? (NSInteger)access.level - 1 : 0; }
- (BOOL)isAccessibilityFocused { return focused; }
- (void)setAccessibilityFocused:(BOOL)on { if (on) bn_focus(self); }
/* What has no meaning for a node is not offered. */
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s {
    if (sel_isEqual(s, @selector(accessibilityPerformPress))) return wants & BN_WANTS_PRESS && bn_enabled(self);
    if (sel_isEqual(s, @selector(accessibilityPerformShowMenu))) return (wants & BN_WANTS_CONTEXT) != 0;
    if (sel_isEqual(s, @selector(isAccessibilityExpanded))) return access.expanded != 0;
    if (sel_isEqual(s, @selector(isAccessibilitySelected))) return access.selected != 0;
    if (sel_isEqual(s, @selector(accessibilityDisclosureLevel))) return access.level != 0 && access.role != BN_ROLE_HEADING;
    if (sel_isEqual(s, @selector(setAccessibilityFocused:))) return (wants & BN_FOCUSABLE) != 0;
    if (sel_isEqual(s, @selector(setAccessibilityValue:))) return NO;
    return [super isAccessibilitySelectorAllowed:s];
}
- (NSArray *)accessibilityChildren { return access.hidden || (folds(self) && self.isAccessibilityElement) ? @[] : [super accessibilityChildren]; }
/* AppKit does not see transforms. */
- (NSRect)accessibilityFrame {
    NSWindow *w = self.window;
    return w ? [w convertRectToScreen:[bn_stage convertRect:bn_on_stage(self) toView:nil]] : NSZeroRect;
}
- (BOOL)accessibilityPerformPress {
    if (!(wants & BN_WANTS_PRESS) || !bn_enabled(self)) return NO;
    bn_push((BnEvent){.kind = BN_EV_PRESS, .id = nid, .a = 1});
    return YES;
}
- (BOOL)accessibilityPerformShowMenu {
    if (!(wants & BN_WANTS_CONTEXT) || !bn_enabled(self)) return NO;
    bn_push((BnEvent){.kind = BN_EV_CONTEXT, .id = nid, .a = self.bounds.size.width / 2, .b = self.bounds.size.height / 2});
    return YES;
}
@end
