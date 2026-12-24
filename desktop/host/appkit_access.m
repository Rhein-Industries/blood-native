// Ported from nsh crates/nsh-platform-macos/src/access.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What VoiceOver and other assistive tools see. A node that only groups others is passed over; a
 * button, a link or a tab is one element, named by the text inside it, in which only other controls
 * are elements as well. AppKit's own fields and controls speak for themselves and get only the name
 * the app gives them. */
#import "appkit_host.h"

static BOOL plain(uint8_t role) { return role == BN_ROLE_NONE; }
static BOOL folds(BNView *v) {
    uint8_t r = v->access.role;
    return r == BN_ROLE_BUTTON || r == BN_ROLE_LINK || r == BN_ROLE_CHECKBOX || r == BN_ROLE_SWITCH || r == BN_ROLE_RADIO || r == BN_ROLE_TAB || r == BN_ROLE_MENU_ITEM
        || r == BN_ROLE_MENU_ITEM_CHECKBOX || r == BN_ROLE_MENU_ITEM_RADIO || r == BN_ROLE_OPTION || r == BN_ROLE_HEADING || (plain(r) && v->wants & BN_WANTS_PRESS);
}

/* What is an element of its own wherever it is. */
static BOOL is_control(BNView *v) { return v->edit || v->kind == BN_KIND_CONTROL || (folds(v) && v->access.role != BN_ROLE_HEADING); }

/* The text in a node, in the order in which it is read. */
static void collect_text(BNView *v, NSMutableArray *out) {
    if (v.isHidden || v->access.hidden) return;
    if (v->access_label.length) { [out addObject:v->access_label]; return; }
    if (v->text) [out addObject:v->text->plain];
    for (BNView *c in bn_children(v)) if (!is_control(c)) collect_text(c, out);
}

static NSString *name_of(BNView *v) {
    if (v->access_label.length) return v->access_label;
    if (!folds(v)) return nil;
    NSMutableArray *parts = [NSMutableArray array];
    collect_text(v, parts);
    return parts.count ? [parts componentsJoinedByString:@" "] : nil;
}

/* What AppKit has for its own views holds until the app says something else, and again after that. */
void bn_view_flush_access(BNView *v) {
#ifndef GNUSTEP
    NSView *to = v->edit ?: v->kind == BN_KIND_CONTROL ? v->inner : nil;
    if (!to) return;
    NSString *label = v->access_label.length ? v->access_label : v->hint ? v->hint->plain : nil;
    if (!label && [to isKindOfClass:[NSTextField class]]) label = ((NSTextField *)to).placeholderAttributedString.string;
    NSString *help = v->access_hint.length ? v->access_hint : nil, *value = v->access_value.length ? v->access_value : nil;
    if (label || v->told & 1) to.accessibilityLabel = label;
    if (help || v->told & 2) to.accessibilityHelp = help;
    if (value || v->told & 4) to.accessibilityValueDescription = value;
    v->told = (label ? 1 : 0) | (help ? 2 : 0) | (value ? 4 : 0);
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

/* What was there from the start is not news, but an alert is, whenever it appears. */
void bn_read_out(uint64_t since) {
    for (BNView *v in news) {
        if (!v.window || (v->access.role == BN_ROLE_STATUS && v->born > since)) continue;
        NSMutableArray *parts = [NSMutableArray array];
        collect_text(v, parts);
        if (![parts componentsJoinedByString:@""].length) continue;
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

static BOOL is_element(BNView *v) { return v->edit || v->kind == BN_KIND_CONTROL || v.isAccessibilityElement; }

/* The controls in a node that is one element itself. */
static void collect_controls(BNView *v, NSMutableArray *out) {
    for (BNView *c in bn_children(v)) {
        if (c.isHidden || c->access.hidden) continue;
        if (is_control(c)) [out addObject:c]; else collect_controls(c, out);
    }
}

static NSArray *elements(NSArray *views) {
#ifdef GNUSTEP
    return views;
#else
    return NSAccessibilityUnignoredChildren(views);
#endif
}

/* Behind a modal overlay there is nothing for a screen reader either. */
static NSArray *in_reach(void) {
    NSMutableArray *out = [NSMutableArray array];
    for (BNView *v in bn_children(bn_stage)) {
        if (v->layer_no > 0 && v->wants & BN_MODAL) [out removeAllObjects];
        [out addObject:v];
    }
    return out;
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
- (void)setAccessibilityFocused:(BOOL)on { if (on && bn_reached(self)) bn_focus(self); }
- (BOOL)isAccessibilityModal { return layer_no > 0 && wants & BN_MODAL; }
/* What has no meaning for a node is not offered. */
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s {
    if (sel_isEqual(s, @selector(accessibilityPerformPress))) return (wants & BN_WANTS_PRESS && ![self links].count) || [self links].count == 1;
    if (sel_isEqual(s, @selector(accessibilityPerformShowMenu))) return (wants & BN_WANTS_CONTEXT) != 0;
    if (sel_isEqual(s, @selector(isAccessibilityExpanded))) return access.expanded != 0;
    if (sel_isEqual(s, @selector(isAccessibilitySelected))) return access.selected != 0;
    if (sel_isEqual(s, @selector(accessibilityDisclosureLevel))) return access.level != 0 && access.role != BN_ROLE_HEADING;
    if (sel_isEqual(s, @selector(setAccessibilityFocused:))) return (wants & BN_FOCUSABLE) != 0;
    if (sel_isEqual(s, @selector(setAccessibilityValue:))) return NO;
    return [super isAccessibilitySelectorAllowed:s];
}
- (NSArray *)accessibilityChildren {
    if (self == bn_stage) return elements(in_reach());
    if (access.hidden) return @[];
    if (!folds(self) || !self.isAccessibilityElement) return [super accessibilityChildren];
    NSMutableArray *out = [NSMutableArray array];
    collect_controls(self, out);
    return elements(out);
}
/* The element at a place, which AppKit would look for without transforms and behind overlays. */
- (id)accessibilityHitTest:(NSPoint)p {
    BNView *found = nil;
    for (BNView *v = bn_hit([self.window convertPointFromScreen:p]); v; v = bn_parent(v)) {
        if (v->access.hidden) found = nil;
        else if (is_element(v) && (!found || (folds(v) && !is_control(found)))) found = v;
    }
    if (!found) return bn_stage;
#ifndef GNUSTEP
    if (found->edit || found->kind == BN_KIND_CONTROL) return [found->inner accessibilityHitTest:p] ?: found;
#endif
    return found;
}
/* AppKit does not see transforms. */
- (NSRect)accessibilityFrame {
    NSWindow *w = self.window;
    return w ? [w convertRectToScreen:[bn_stage convertRect:bn_on_stage(self) toView:nil]] : NSZeroRect;
}
/* The links in a text, each as its address and what is written there. */
- (NSArray<NSArray<NSString *> *> *)links {
    NSMutableArray *out = [NSMutableArray array];
    [text eachLink:^(NSString *link, NSString *words) { [out addObject:@[link, words]]; }];
    return out;
}
- (BOOL)accessibilityPerformPress {
    NSArray<NSArray<NSString *> *> *all = [self links];
    if (!bn_enabled(self) || !bn_reached(self)) return NO;
    return all.count == 1 ? bn_press_link(self, all[0][0]) : bn_press(self);
}
#ifndef GNUSTEP
/* One of several links is chosen from a menu. */
- (NSArray<NSAccessibilityCustomAction *> *)accessibilityCustomActions {
    NSMutableArray *out = [NSMutableArray array];
    __weak BNView *me = self;
    for (NSArray<NSString *> *l in [self links]) {
        NSString *address = l[0];
        [out addObject:[[NSAccessibilityCustomAction alloc] initWithName:l[1] handler:^BOOL {
            BNView *v = me;
            return v && bn_enabled(v) && bn_reached(v) && bn_press_link(v, address);
        }]];
    }
    return out.count > 1 ? out : nil;
}
#endif
- (BOOL)accessibilityPerformShowMenu { return wants & BN_WANTS_CONTEXT && bn_enabled(self) && bn_reached(self) && bn_open_context(self); }
@end
