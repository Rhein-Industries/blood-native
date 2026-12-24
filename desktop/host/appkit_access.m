// Ported from nsh crates/nsh-platform-macos/src/{access,access/scroll_bar,access/text_spans}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What VoiceOver and other assistive tools see. A node that only groups others is passed over; a
 * button, a link or a tab is one element, named by the text inside it, in which only other controls
 * are elements as well. A text with links is not one element but several, so that VoiceOver can step to
 * each link and list it. AppKit's own fields and controls speak for themselves and get only the name
 * the app gives them. */
#import "appkit_host.h"

static BOOL plain(uint8_t role) { return role == BN_ROLE_NONE; }
static BOOL folds(BNView *v) {
    uint8_t r = v->access.role;
    if (v->access.skipped) return NO;
    return v->access.one || r == BN_ROLE_BUTTON || r == BN_ROLE_IMAGE_BUTTON || r == BN_ROLE_KEYBOARD_KEY || r == BN_ROLE_LINK || r == BN_ROLE_CHECKBOX || r == BN_ROLE_SWITCH || r == BN_ROLE_RADIO || r == BN_ROLE_TAB || r == BN_ROLE_MENU_ITEM
        || r == BN_ROLE_MENU_ITEM_CHECKBOX || r == BN_ROLE_MENU_ITEM_RADIO || r == BN_ROLE_OPTION || r == BN_ROLE_HEADING || (plain(r) && v->wants & BN_WANTS_PRESS);
}

/* What is an element of its own wherever it is. */
static BOOL is_control(BNView *v) { return v->edit || v->kind == BN_KIND_CONTROL || (folds(v) && v->access.role != BN_ROLE_HEADING && !v->access.one); }

/* The text in a node, in the order in which it is read; with `all` also that of the controls in it. */
static void collect(BNView *v, NSMutableArray *out, BOOL all) {
    if (v.isHidden || v->access.hidden) return;
    if (v->access_label.length) { [out addObject:v->access_label]; return; }
    if (v->text) [out addObject:v->text->plain];
    for (BNView *c in bn_children(v)) if (all || !is_control(c)) collect(c, out, all);
}
static void collect_text(BNView *v, NSMutableArray *out) { collect(v, out, v->access.one); }

static NSString *name_of(BNView *v) {
    if (v->access_label.length) return v->access_label;
    if (!folds(v)) return nil;
    NSMutableArray *parts = [NSMutableArray array];
    collect_text(v, parts);
    return parts.count ? [parts componentsJoinedByString:@" "] : nil;
}

/* What explains a node: its own hint, more about it, and the text of the node that describes it, each a
 * sentence of its own, so that it is read with a pause between them. */
static NSString *sentences(NSArray<NSString *> *parts) {
    NSMutableString *all = [NSMutableString string];
    for (NSString *part in parts) {
        if (!part.length) continue;
        if (all.length) {
            unichar end = [all characterAtIndex:all.length - 1];
            /* A full-width mark needs no space after it. */
            if (end == '.' || end == '!' || end == '?' || end == 0x2026) [all appendString:@" "];
            else if (end != 0x3002 && end != 0xff01 && end != 0xff1f) [all appendString:@". "];
        }
        [all appendString:part];
    }
    return all.length ? all : nil;
}
static NSString *help_of(BNView *v) {
    BNView *by = v->access.described_by ? bn_find(v->access.described_by) : nil;
    NSMutableArray *parts = [NSMutableArray array];
    if (v->access_hint.length) [parts addObject:v->access_hint];
    if (v->access_more.length) [parts addObject:v->access_more];
    if (by) {
        NSMutableArray *told = [NSMutableArray array];
        collect_text(by, told);
        [parts addObject:[told componentsJoinedByString:@" "]];
    }
    return sentences(parts);
}

/* Numbers of a control that AppKit has none for; an end that is open is not told. */
static NSNumber *number_in(BNView *v, double x) { return v->access.ranged && x - x == 0 ? @(x) : nil; }

/* ---- actions of the app's own ---- */

static BOOL offers(BNView *v, NSString *name) {
    for (NSArray *a in v->actions) if ([a[0] isEqual:name]) return YES;
    return NO;
}

/* Has the app do it, if it offers that. */
BOOL bn_act(BNView *v, NSString *name) {
    if (!v || !offers(v, name) || !bn_enabled(v) || !bn_reached(v)) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_ACTION, .text = name});
    return YES;
}

#ifndef GNUSTEP
/* Those that stand for something an assistive tool has a word of its own for. The others are offered by
 * their labels. */
static BOOL is_common(NSString *name) { return [@[@"activate", @"longpress", @"increment", @"decrement", @"expand", @"collapse", @"escape", @"magicTap"] containsObject:name]; }

static NSArray<NSAccessibilityCustomAction *> *own_actions(BNView *v) {
    NSMutableArray *out = [NSMutableArray array];
    __weak BNView *of = v;
    for (NSArray<NSString *> *a in v->actions) {
        if (is_common(a[0])) continue;
        NSString *name = a[0];
        [out addObject:[[NSAccessibilityCustomAction alloc] initWithName:a[1].length ? a[1] : name handler:^BOOL { return bn_act(of, name); }]];
    }
    return out.count ? out : nil;
}
#endif

/* What AppKit has for its own views holds until the app says something else, and again after that. */
void bn_view_flush_access(BNView *v) {
#ifndef GNUSTEP
    NSView *to = v->edit ?: v->kind == BN_KIND_CONTROL ? v->inner : nil;
    if (!to) return;
    NSString *label = v->access_label.length ? v->access_label : v->hint ? v->hint->plain : nil;
    if (!label && [to isKindOfClass:[NSTextField class]]) label = ((NSTextField *)to).placeholderAttributedString.string;
    NSString *help = help_of(v), *value = v->access_value.length ? v->access_value : nil;
    if (label || v->told & 1) to.accessibilityLabel = label;
    if (help || v->told & 2) to.accessibilityHelp = help;
    if (value || v->told & 4) to.accessibilityValueDescription = value;
    v->told = (label ? 1 : 0) | (help ? 2 : 0) | (value ? 4 : 0);
    to.accessibilityHidden = v->access.hidden;
    to.accessibilityRequired = v->access.required;
    to.accessibilityIdentifier = v->access_id;
    if (v->actions.count || to.accessibilityCustomActions.count) to.accessibilityCustomActions = own_actions(v);
#else
    (void)v;
#endif
}

/* Fields whose help is the text of another node, which may come later or change. */
static NSHashTable<BNView *> *explained;

/* The units of a text in UTF-16 before a place counted in bytes. */
static NSUInteger units_to(NSData *bytes, uint64_t to) {
    NSData *part = [bytes subdataWithRange:NSMakeRange(0, (NSUInteger)MIN(to, bytes.length))];
    return [[NSString alloc] initWithData:part encoding:NSUTF8StringEncoding].length;
}

/* The text that the app draws itself, with its selection and its lines. */
static void set_text(BNView *v, BnAccess a) {
    NSString *was = v->told_text;
    NSRange was_selected = v->told_selected;
    v->told_text = a.has_text ? bn_string(a.text) : nil;
    v->told_lines = nil;
    if (!a.has_text) return;
    NSData *bytes = [v->told_text dataUsingEncoding:NSUTF8StringEncoding];
    NSUInteger from = units_to(bytes, MIN(a.text_from, a.text_to)), to = units_to(bytes, MAX(a.text_from, a.text_to));
    v->told_before = (NSUInteger)a.text_skipped;
    v->told_selected = NSMakeRange(from, to - from);
    NSMutableArray *lines = [NSMutableArray array];
    BnIn in = a.lines;
    for (uint32_t i = 0; i < a.n_lines; i++) {
        BnLine l = bn_line(&in);
        NSUInteger start = units_to(bytes, l.from), end = units_to(bytes, MAX(l.from, l.to));
        [lines addObject:@[[NSValue valueWithRange:NSMakeRange(start, end - start)], [NSValue valueWithRect:NSMakeRect(l.box.x, l.box.y, l.box.w, l.box.h)]]];
    }
    v->told_lines = lines;
    if (!v->shown) return;
    if (![was isEqual:v->told_text]) NSAccessibilityPostNotification(v, NSAccessibilityValueChangedNotification);
    if (!NSEqualRanges(was_selected, v->told_selected)) NSAccessibilityPostNotification(v, NSAccessibilitySelectedTextChangedNotification);
}

static void label_changed(BNView *v);

void bn_view_set_access(BNView *v, BnAccess a) {
    NSMutableArray *actions = [NSMutableArray array];
    BnIn in = a.actions;
    for (int i = 0; i < a.n_actions; i++) { BnAction one = bn_action(&in); [actions addObject:@[bn_string(one.name), bn_string(one.label)]]; }
    v->actions = actions;
    set_text(v, a);
    NSString *label = bn_string(a.label), *value = bn_string(a.value);
    BOOL new_name = v->access_label && ![label isEqual:v->access_label];
    BOOL new_words = ![label isEqual:v->access_label ?: @""], new_alert = a.role == BN_ROLE_ALERT && v->access.role != BN_ROLE_ALERT;
    BOOL new_value = ![value isEqual:v->access_value ?: @""] || a.checked != v->access.checked || a.pressed != v->access.pressed || (a.ranged && a.now != v->access.now);
    BOOL new_active = a.active && a.active != v->access.active;
    v->access = a;
    /* The bytes behind these are gone with the buffer. */
    v->access.label = v->access.hint = v->access.value = v->access.description = v->access.test_id = (BnStr){"", 0};
    v->access.n_actions = 0;
    v->access.actions = v->access.lines = (BnIn){0};
    v->access.text = (BnStr){"", 0};
    v->access.n_lines = 0;
    v->access_label = label;
    v->access_hint = bn_string(a.hint);
    v->access_more = bn_string(a.description);
    v->access_id = bn_string(a.test_id);
    v->access_value = value;
    if (!explained) explained = [NSHashTable weakObjectsHashTable];
    if (a.described_by && (v->edit || v->kind == BN_KIND_CONTROL)) [explained addObject:v]; else [explained removeObject:v];
    bn_view_flush_access(v);
    /* A text is told as content; a label that is new or has changed is told here. */
    if ((new_words && label.length && !v->text) || new_alert) label_changed(v);
    if (!v->shown) return;
    if (new_value) NSAccessibilityPostNotification(v, NSAccessibilityValueChangedNotification);
    if (new_active) {
        /* A field's notifications go out from its cell. */
        id from = [v->edit isKindOfClass:[NSControl class]] ? ((NSControl *)v->edit).cell : v->edit ?: v;
        NSAccessibilityPostNotification(from, NSAccessibilitySelectedChildrenChangedNotification);
    }
    if (new_name) NSAccessibilityPostNotification(v, NSAccessibilityTitleChangedNotification);
}

/* ---- messages that are read out when they change ---- */

static NSMutableOrderedSet<BNView *> *news;

/* 0 if a change in it is not read out, 1 when nothing else is said, 2 at once. */
static int urgency(BNView *v) {
    return v->access.live ? v->access.live : v->access.role == BN_ROLE_ALERT ? 2 : v->access.role == BN_ROLE_STATUS ? 1 : 0;
}

void bn_text_changed(BNView *v) {
    for (; v; v = bn_parent(v)) {
        if (!urgency(v)) continue;
        if (!news) news = [NSMutableOrderedSet orderedSet];
        [news addObject:v];
        return;
    }
}

/* In an alert the whole alert is read again, and a live node by itself. */
static void label_changed(BNView *v) {
    for (BNView *u = v; u; u = bn_parent(u)) if (u->access.role == BN_ROLE_ALERT) { bn_text_changed(u); return; }
    if (v->access.live) bn_text_changed(v);
}

/* What was there from the start is not news, but an alert is, whenever it appears. */
void bn_read_out(uint64_t since) {
    for (BNView *v in explained.allObjects) if (v.window) bn_view_flush_access(v);
    for (BNView *v in news) {
        if (!v.window || (v->access.role != BN_ROLE_ALERT && v->born > since)) continue;
        NSMutableArray *parts = [NSMutableArray array];
        collect_text(v, parts);
        if (![parts componentsJoinedByString:@""].length) continue;
        NSAccessibilityPriorityLevel level = urgency(v) == 2 ? NSAccessibilityPriorityHigh : NSAccessibilityPriorityMedium;
        NSAccessibilityPostNotificationWithUserInfo(NSApp.mainWindow ?: v.window, NSAccessibilityAnnouncementRequestedNotification,
            @{NSAccessibilityAnnouncementKey: [parts componentsJoinedByString:@" "], NSAccessibilityPriorityKey: @(level)});
    }
    [news removeAllObjects];
}

/* An element of AppKit's own stands for a field or a control. The keyboard comes along where it can. */
void bn_reader_goes_to(BNView *v) {
    if (!v || !v.window || !bn_reached(v)) return;
    if (v->wants & BN_TAB_STOP || v->edit) bn_apply_focus(v);
    id element = v->edit ?: v->kind == BN_KIND_CONTROL && v->inner ? v->inner : v;
    NSAccessibilityPostNotificationWithUserInfo(v, NSAccessibilityLayoutChangedNotification, @{NSAccessibilityUIElementsKey: @[element]});
}

/* ---- one element ---- */

typedef struct { __unsafe_unretained NSAccessibilityRole role; __unsafe_unretained NSAccessibilitySubrole subrole; } Kind;

static Kind kind_of(BNView *v) {
    /* A button that stays down, as WebKit has it. */
    if (v->access.role == BN_ROLE_BUTTON && v->access.pressed) return (Kind){NSAccessibilityCheckBoxRole, NSAccessibilityToggleSubrole};
    switch (v->access.role) {
    case BN_ROLE_BUTTON: case BN_ROLE_IMAGE_BUTTON: case BN_ROLE_KEYBOARD_KEY: return (Kind){NSAccessibilityButtonRole, nil};
    case BN_ROLE_LINK: return (Kind){NSAccessibilityLinkRole, nil};
    case BN_ROLE_CHECKBOX: return (Kind){NSAccessibilityCheckBoxRole, nil};
    case BN_ROLE_SWITCH: return (Kind){NSAccessibilityCheckBoxRole, NSAccessibilitySwitchSubrole};
    case BN_ROLE_RADIO: return (Kind){NSAccessibilityRadioButtonRole, nil};
    case BN_ROLE_RADIO_GROUP: return (Kind){NSAccessibilityRadioGroupRole, nil};
    case BN_ROLE_SLIDER: return (Kind){NSAccessibilitySliderRole, nil};
    case BN_ROLE_PROGRESS: return (Kind){NSAccessibilityProgressIndicatorRole, nil};
    case BN_ROLE_METER: return (Kind){NSAccessibilityLevelIndicatorRole, nil};
    case BN_ROLE_SPIN_BUTTON: return (Kind){NSAccessibilityIncrementorRole, nil};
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
    case BN_ROLE_STATIC_TEXT: return (Kind){NSAccessibilityStaticTextRole, nil};
    case BN_ROLE_SCROLL_BAR: return (Kind){NSAccessibilityScrollBarRole, nil};
    case BN_ROLE_TIMER: return (Kind){NSAccessibilityGroupRole, @"AXApplicationTimer"};
    case BN_ROLE_SUMMARY: case BN_ROLE_ROW_GROUP: return (Kind){NSAccessibilityGroupRole, nil};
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

@class BNSpan;
static NSArray<BNSpan *> *links_in(BNView *v);

/* The controls in a node that is one element itself, and the links in its texts. */
static void collect_controls(BNView *v, NSMutableArray *out) {
    [out addObjectsFromArray:links_in(v)];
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

/* The app sees to it with the arrow keys, as when the user presses them. */
BOOL bn_ask_for_more(BNView *v, BOOL more) {
    if (!v || !v->access.ranged || v->access.read_only || !bn_enabled(v) || !bn_reached(v)) return NO;
    bn_ask_for_key(v, more ? @"ArrowUp" : @"ArrowDown");
    return YES;
}

/* ---- a text with links ---- */

/* A link, or the words between two of them. */
@interface BNSpan : NSAccessibilityElement {
@public
    __weak BNView *owner;
    NSString *link, *words; /* no `link` for plain words */
    NSRange range;          /* of what is shown; empty if it was cut away */
}
@end
static NSArray<BNSpan *> *spans_in(BNView *v);
@implementation BNSpan
/* An assistive tool keeps the element while the text goes on changing. Returns the view, unless the
 * part is no longer there. */
- (BNView *)now {
    BNView *v = owner;
    return v && [spans_in(v) indexOfObjectIdenticalTo:self] != NSNotFound ? v : nil;
}
- (BOOL)isAccessibilityElement { return YES; }
- (NSAccessibilityRole)accessibilityRole { return link ? NSAccessibilityLinkRole : NSAccessibilityStaticTextRole; }
- (NSString *)accessibilityRoleDescription { return NSAccessibilityRoleDescription(self.accessibilityRole, nil); }
- (NSString *)accessibilityLabel { [self now]; return link ? words : nil; }
- (id)accessibilityValue { [self now]; return link ? nil : words; }
- (NSURL *)accessibilityURL { [self now]; return link ? [NSURL URLWithString:link] : nil; }
- (id)accessibilityParent {
#ifdef GNUSTEP
    return owner;
#else
    BNView *v = owner;
    return v ? NSAccessibilityUnignoredAncestor(v) : nil;
#endif
}
- (id)accessibilityWindow { return owner.window; }
- (id)accessibilityTopLevelUIElement { return owner.window; }
- (BOOL)isAccessibilityEnabled { BNView *v = [self now]; return v && bn_enabled(v); }
/* One that was cut away is where the text is. */
- (NSRect)accessibilityFrame {
    BNView *v = [self now];
    if (!v || !v->text) return NSZeroRect;
    NSRect in = bn_inside(v), r = range.length ? NSOffsetRect([v->text boxOf:range], in.origin.x, in.origin.y) : v.bounds;
    return bn_on_screen(v, r);
}
- (BOOL)accessibilityPerformPress {
    BNView *v = [self now];
    return link && v && bn_enabled(v) && bn_reached(v) && bn_press_link(v, link);
}
@end

/* They stay the same elements as long as the text does, so that VoiceOver keeps its place. */
static NSArray<BNSpan *> *spans_in(BNView *v) {
    if (!v->text || !v->text->has_links) return @[];
    if (v->spans_of != v->text) {
        NSArray<BNSpan *> *was = v->spans;
        NSMutableArray *all = [NSMutableArray array];
        [v->text eachPart:^(NSString *link, NSString *words, NSRange range) {
            if (![words stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].length) return;
            BNSpan *old = all.count < was.count ? was[all.count] : nil;
            BNSpan *s = old && (old->link != nil) == (link != nil) ? old : [BNSpan new];
            s->owner = v;
            s->link = link;
            s->words = words;
            s->range = range;
            [all addObject:s];
        }];
        v->spans = all;
        v->spans_of = v->text;
    }
    return v->spans;
}

static NSArray<BNSpan *> *links_in(BNView *v) {
    NSMutableArray *out = [NSMutableArray array];
    for (BNSpan *s in spans_in(v)) if (s->link) [out addObject:s];
    return out;
}

/* Whether it is told part by part. A text with a role of its own, such as a heading, and one that the app
 * says more about, is one element that has its links inside. */
static BOOL in_parts(BNView *v) { return !v->access.one && v->text && v->text->has_links && plain(v->access.role) && !v->access_label.length && !v->access_hint.length && !v->access_more.length && !v->access_value.length; }

/* Attributes that WebKit has and AppKit declares nothing for. VoiceOver knows them. */
static id web_attribute(BNView *v, NSString *name) {
    const BnAccess *a = &v->access;
    if ([name isEqual:@"AXInvalid"]) return a->invalid ? @"true" : nil;
    if ([name isEqual:@"AXElementBusy"]) return a->busy ? @YES : nil;
    if ([name isEqual:@"AXARIAPosInSet"]) return a->position ? @(a->position) : nil;
    if ([name isEqual:@"AXARIASetSize"]) return a->count ? @(a->count) : nil;
    static NSString *const now[] = {nil, @"true", @"page", @"step", @"location", @"date", @"time"}, *const opens[] = {nil, @"menu", @"listbox", @"tree", @"grid", @"dialog"};
    if ([name isEqual:@"AXARIACurrent"]) return a->current < 7 ? now[a->current] : nil;
    if ([name isEqual:@"AXHasPopup"]) return a->popup ? @YES : nil;
    if ([name isEqual:@"AXPopupValue"]) return a->popup < 6 ? opens[a->popup] : nil;
    return nil;
}

/* Whether a link is there: the box of words that go on over several lines may lie around it. */
static BOOL link_under(BNView *v, NSPoint on_screen) {
    NSPoint p = bn_local(v, [v.window convertPointFromScreen:on_screen]);
    NSRect in = bn_inside(v);
    return [v->text linkAt:NSMakePoint(p.x - in.origin.x, p.y - in.origin.y)] != nil;
}

static BOOL is_about_text(SEL s) {
    const SEL all[] = {@selector(accessibilityNumberOfCharacters), @selector(accessibilitySelectedTextRange), @selector(accessibilitySelectedText), @selector(accessibilityVisibleCharacterRange),
                       @selector(accessibilityStringForRange:), @selector(accessibilityAttributedStringForRange:), @selector(accessibilityLineForIndex:), @selector(accessibilityInsertionPointLineNumber),
                       @selector(accessibilityRangeForLine:), @selector(accessibilityFrameForRange:)};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (sel_isEqual(s, all[i])) return YES;
    return NO;
}

@interface NSObject (BnAccessibility)
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)name;
@end

@implementation BNView (Access)
- (BOOL)isAccessibilityElement {
    if (self == bn_stage || access.hidden || edit || kind == BN_KIND_CONTROL) return NO;
    if (in_parts(self) || access.skipped) return NO;
    if (access.one) return YES;
    if (!plain(access.role) || text || wants & BN_WANTS_PRESS) return YES;
    /* A picture without a name is decoration. */
    return access_label.length > 0;
}
- (NSAccessibilityRole)accessibilityRole { return kind_of(self).role; }
- (NSAccessibilitySubrole)accessibilitySubrole { return kind_of(self).subrole; }
- (NSString *)accessibilityRoleDescription { Kind k = kind_of(self); return NSAccessibilityRoleDescription(k.role, k.subrole); }
/* VoiceOver reads static text by its value. A label or a value of the app's own goes there, and then
 * there is no label beside it, which would be read as well. */
- (BOOL)saysByValue {
    return (access_label.length || access_value.length) && [self.accessibilityRole isEqual:NSAccessibilityStaticTextRole] && !access.checked && !access.ranged && !told_text;
}
- (NSString *)accessibilityLabel { return self.saysByValue ? nil : name_of(self); }
- (NSString *)accessibilityIdentifier { return access_id.length ? access_id : nil; }
- (NSString *)accessibilityHelp { return help_of(self); }
- (id)accessibilityValue {
    if (access.pressed && access.role == BN_ROLE_BUTTON) return access.pressed == 3 ? @2 : @(access.pressed == 2);
    if (access.checked) return access.checked == 3 ? @2 : @(access.checked == 2);
    if (access.role == BN_ROLE_RADIO || access.role == BN_ROLE_TAB) return @(access.selected == 2);
    if (access.role == BN_ROLE_HEADING) return @(MAX(access.level, 1));
    if (access.ranged) return number_in(self, access.now);
    if (told_text) return told_text;
    if (self.saysByValue) {
        NSString *name = name_of(self) ?: (text ? text->plain : nil);
        return !access_value.length ? name : name.length ? [NSString stringWithFormat:@"%@, %@", name, access_value] : access_value;
    }
    if (access_value.length) return access_value;
    if ([self.accessibilityRole isEqual:NSAccessibilityStaticTextRole]) return text ? text->plain : name_of(self);
    return nil;
}
- (NSString *)accessibilityValueDescription { return access.ranged && access_value.length ? access_value : nil; }
- (id)accessibilityMinValue { return number_in(self, access.min); }
- (id)accessibilityMaxValue { return number_in(self, access.max); }
- (NSAccessibilityOrientation)accessibilityOrientation {
    return access.orientation == 1 ? NSAccessibilityOrientationHorizontal : access.orientation == 2 ? NSAccessibilityOrientationVertical : NSAccessibilityOrientationUnknown;
}
- (BOOL)isAccessibilityRequired { return access.required; }
- (BOOL)accessibilityPerformIncrement { return bn_act(self, @"increment") || bn_ask_for_more(self, YES); }
- (BOOL)accessibilityPerformDecrement { return bn_act(self, @"decrement") || bn_ask_for_more(self, NO); }
- (BOOL)accessibilityPerformCancel { return bn_act(self, @"escape"); }
#ifndef GNUSTEP
- (NSArray<NSAccessibilityCustomAction *> *)accessibilityCustomActions { return own_actions(self); }
#endif
/* What is active inside while the focus stays here, and what this one changes elsewhere. */
- (NSArray *)accessibilitySelectedChildren {
    BNView *on = access.active ? bn_find(access.active) : nil;
    return on ? @[on] : nil;
}
- (NSArray *)accessibilityLinkedUIElements {
    BNView *to = access.controls ? bn_find(access.controls) : nil;
    return to ? @[to->edit ?: to] : nil;
}
- (NSArray *)accessibilityAttributeNames {
    NSMutableArray *all = [NSMutableArray arrayWithArray:[NSView instancesRespondToSelector:_cmd] ? [super accessibilityAttributeNames] : @[]];
    for (NSString *n in @[@"AXInvalid", @"AXElementBusy", @"AXARIAPosInSet", @"AXARIASetSize", @"AXARIACurrent", @"AXHasPopup", @"AXPopupValue"]) if (web_attribute(self, n)) [all addObject:n];
    return all;
}
- (id)accessibilityAttributeValue:(NSString *)name { return web_attribute(self, name) ?: [NSView instancesRespondToSelector:_cmd] ? [super accessibilityAttributeValue:name] : nil; }
- (BOOL)isAccessibilityEnabled { return !access.disabled && bn_enabled(self); }
- (BOOL)isAccessibilitySelected { return access.selected == 2; }
- (BOOL)isAccessibilityExpanded { return access.expanded == 2; }
- (void)setAccessibilityExpanded:(BOOL)on { if (on != (access.expanded == 2) && !bn_act(self, on ? @"expand" : @"collapse")) [self accessibilityPerformPress]; }
- (NSInteger)accessibilityDisclosureLevel { return access.level ? (NSInteger)access.level - 1 : 0; }
- (BOOL)isAccessibilityFocused { return focused; }
- (void)setAccessibilityFocused:(BOOL)on { if (on && bn_reached(self)) bn_focus(self); }
- (BOOL)isAccessibilityModal { return layer_no > 0 && wants & BN_MODAL; }
/* What has no meaning for a node is not offered. */
- (BOOL)isAccessibilitySelectorAllowed:(SEL)s {
    int in_table = bn_table_allows(self, s);
    if (in_table >= 0) return in_table != 0;
    if (is_about_text(s)) return told_text != nil || (text && text->head.selectable);
    if (sel_isEqual(s, @selector(accessibilityPerformPress)) && offers(self, @"activate")) return YES;
    if (sel_isEqual(s, @selector(accessibilityPerformIncrement)) && offers(self, @"increment")) return YES;
    if (sel_isEqual(s, @selector(accessibilityPerformDecrement)) && offers(self, @"decrement")) return YES;
    if (sel_isEqual(s, @selector(accessibilityPerformShowMenu)) && offers(self, @"longpress")) return YES;
    if (sel_isEqual(s, @selector(accessibilityPerformCancel))) return offers(self, @"escape");
    if (sel_isEqual(s, @selector(setAccessibilityExpanded:))) return offers(self, @"expand") || offers(self, @"collapse") || (access.expanded && wants & BN_WANTS_PRESS);
    if (sel_isEqual(s, @selector(accessibilityPerformPress))) return (wants & BN_WANTS_PRESS && !links_in(self).count) || links_in(self).count == 1;
    if (sel_isEqual(s, @selector(accessibilityPerformIncrement)) || sel_isEqual(s, @selector(accessibilityPerformDecrement))) {
        return access.ranged && !access.read_only && (access.role == BN_ROLE_SLIDER || access.role == BN_ROLE_SPIN_BUTTON);
    }
    if (sel_isEqual(s, @selector(accessibilityMinValue))) return number_in(self, access.min) != nil;
    if (sel_isEqual(s, @selector(accessibilityMaxValue))) return number_in(self, access.max) != nil;
    if (sel_isEqual(s, @selector(accessibilityOrientation))) return access.orientation != 0;
    if (sel_isEqual(s, @selector(isAccessibilityRequired))) return access.required != 0;
    if (sel_isEqual(s, @selector(accessibilitySelectedChildren))) return access.active != 0;
    if (sel_isEqual(s, @selector(accessibilityLinkedUIElements))) return access.controls != 0;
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
    if (access.hidden || access.one) return @[];
    if (in_parts(self)) return spans_in(self);
    if (text && links_in(self).count) return links_in(self);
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
        else if (v->access.one) found = v;
        else if ((is_element(v) || in_parts(v)) && (!found || (folds(v) && !is_control(found)))) found = v;
    }
    if (!found) return bn_stage;
    /* The link there, or the words. */
    for (BNSpan *s in in_parts(found) ? spans_in(found) : links_in(found)) if (NSPointInRect(p, s.accessibilityFrame) && (s->link || !link_under(found, p))) return s;
    if (in_parts(found)) return spans_in(found).firstObject ?: bn_stage;
#ifndef GNUSTEP
    if (found->edit || found->kind == BN_KIND_CONTROL) return [found->inner accessibilityHitTest:p] ?: found;
#endif
    return found;
}
/* AppKit does not see transforms. */
- (NSRect)accessibilityFrame { return bn_on_screen(self, self.bounds); }
- (BOOL)accessibilityPerformPress {
    if (!bn_enabled(self) || !bn_reached(self)) return NO;
    if (bn_act(self, @"activate")) return YES;
    NSArray<BNSpan *> *all = links_in(self);
    return all.count == 1 ? [all[0] accessibilityPerformPress] : bn_press(self);
}
- (BOOL)accessibilityPerformShowMenu { return bn_act(self, @"longpress") || (wants & BN_WANTS_CONTEXT && bn_enabled(self) && bn_reached(self) && bn_open_context(self)); }

/* A text letter by letter: one that the app draws itself, as an editor does, or one that can be selected. */
- (NSString *)readable { return told_text ?: text && text->head.selectable ? text.shown : nil; }
- (NSInteger)accessibilityNumberOfCharacters { return (NSInteger)self.readable.length; }
- (NSRange)accessibilitySelectedTextRange { return told_text ? told_selected : selected; }
- (NSString *)accessibilitySelectedText { return [self accessibilityStringForRange:self.accessibilitySelectedTextRange]; }
- (NSRange)accessibilityVisibleCharacterRange { return NSMakeRange(0, self.readable.length); }
- (NSString *)accessibilityStringForRange:(NSRange)r {
    NSString *s = self.readable;
    return r.location <= s.length && r.length <= s.length - r.location ? [s substringWithRange:r] : nil;
}
- (NSAttributedString *)accessibilityAttributedStringForRange:(NSRange)r {
    NSString *s = [self accessibilityStringForRange:r];
    return s ? [[NSAttributedString alloc] initWithString:s] : nil;
}
/* Lines are known only of a text that the app draws. */
- (NSInteger)accessibilityLineForIndex:(NSInteger)i {
    NSInteger line = 0;
    for (NSUInteger k = 0; k < told_lines.count; k++) if ((NSInteger)[told_lines[k][0] rangeValue].location <= i) line = (NSInteger)k;
    return line;
}
- (NSInteger)accessibilityInsertionPointLineNumber { return [self accessibilityLineForIndex:(NSInteger)NSMaxRange(self.accessibilitySelectedTextRange)]; }
- (NSRange)accessibilityRangeForLine:(NSInteger)line {
    if (!told_lines.count) return line == 0 ? NSMakeRange(0, self.readable.length) : NSMakeRange(NSNotFound, 0);
    return line >= 0 && line < (NSInteger)told_lines.count ? [told_lines[(NSUInteger)line][0] rangeValue] : NSMakeRange(NSNotFound, 0);
}
- (NSRect)accessibilityFrameForRange:(NSRange)r {
    NSRect all = NSZeroRect;
    if (told_text && !r.length && r.location == NSMaxRange(told_selected) && access.text_caret.h > 0) return bn_on_screen(self, NSMakeRect(access.text_caret.x, access.text_caret.y, MAX(access.text_caret.w, 1), access.text_caret.h));
    if (!told_text) {
        if (!text) return NSZeroRect;
        NSRect in = bn_inside(self);
        return bn_on_screen(self, NSOffsetRect([text boxOf:r], in.origin.x, in.origin.y));
    }
    for (NSArray *l in told_lines) {
        NSRange line = [l[0] rangeValue], part = NSIntersectionRange(line, r);
        BOOL bare = !r.length && r.location >= line.location && r.location <= NSMaxRange(line);
        if (!part.length && !bare) continue;
        /* The app says where a line is and not its letters, which are taken to be alike. */
        NSRect whole = [l[1] rectValue];
        double wide = line.length ? whole.size.width / (double)line.length : 0;
        NSUInteger start = (bare ? r.location : part.location) - line.location;
        all = NSUnionRect(all, NSMakeRect(whole.origin.x + wide * (double)start, whole.origin.y, MAX(wide * (double)part.length, 1), whole.size.height));
        if (bare) break;
    }
    return bn_on_screen(self, all);
}
@end

/* ---- AppKit's own fields ---- */

/* The cell of a field is the element that clients read. A combo box keeps the keyboard while its list
 * is open, so its cell says that it is open, which row is lit and which list that is in. */
static BNView *node_of(NSCell *c) { return bn_owner(c.controlView); }

/* AppKit offers a field no way to say that it is wrong. */
static NSArray *with_invalid(NSArray *names, BNView *v) { return v && v->access.invalid ? [names ?: @[] arrayByAddingObject:@"AXInvalid"] : names; }

#define SAYS_INVALID(Super, node) \
    - (NSArray *)accessibilityAttributeNames { \
        return with_invalid([Super instancesRespondToSelector:_cmd] ? [super accessibilityAttributeNames] : @[], node); \
    } \
    - (id)accessibilityAttributeValue:(NSString *)name { \
        BNView *of = node; \
        if (of && of->access.invalid && [name isEqual:@"AXInvalid"]) return @"true"; \
        return [Super instancesRespondToSelector:_cmd] ? [super accessibilityAttributeValue:name] : nil; \
    }

#define CELL_BODY(Super) \
    - (NSAccessibilityRole)accessibilityRole { \
        BNView *v = node_of(self); \
        if (v && v->access.role == BN_ROLE_COMBOBOX) return NSAccessibilityComboBoxRole; \
        return [Super instancesRespondToSelector:_cmd] ? [super accessibilityRole] : NSAccessibilityTextFieldRole; \
    } \
    - (BOOL)isAccessibilityExpanded { \
        BNView *v = node_of(self); \
        if (v && v->access.expanded) return v->access.expanded == 2; \
        return [Super instancesRespondToSelector:_cmd] && [super isAccessibilityExpanded]; \
    } \
    - (NSArray *)accessibilitySelectedChildren { \
        BNView *v = node_of(self); \
        if (v && v->access.active) return v.accessibilitySelectedChildren; \
        return [Super instancesRespondToSelector:_cmd] ? [super accessibilitySelectedChildren] : nil; \
    } \
    - (NSArray *)accessibilityLinkedUIElements { \
        BNView *v = node_of(self); \
        if (v && v->access.controls) return v.accessibilityLinkedUIElements; \
        return [Super instancesRespondToSelector:_cmd] ? [super accessibilityLinkedUIElements] : nil; \
    } \
    /* A plain field is not to be announced as collapsed. */ \
    - (BOOL)isAccessibilitySelectorAllowed:(SEL)s { \
        BNView *v = node_of(self); \
        if (sel_isEqual(s, @selector(isAccessibilityExpanded))) return v && v->access.expanded; \
        return [Super instancesRespondToSelector:_cmd] && [super isAccessibilitySelectorAllowed:s]; \
    } \
    SAYS_INVALID(Super, node_of(self))

@interface BNFieldCell : NSTextFieldCell
@end
@implementation BNFieldCell
CELL_BODY(NSTextFieldCell)
@end
@interface BNSecretCell : NSSecureTextFieldCell
@end
@implementation BNSecretCell
CELL_BODY(NSSecureTextFieldCell)
@end

Class bn_field_cell(BOOL secret) { return secret ? [BNSecretCell class] : [BNFieldCell class]; }

/* A field of several lines, and the editor that a window lends to a field, answer for themselves. */
@interface BNArea : NSTextView
@end
@interface BNArea (Access)
@end
@implementation BNArea (Access)
SAYS_INVALID(NSTextView, bn_owner(self))
@end
