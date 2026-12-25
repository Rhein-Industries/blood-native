// Ported from nsh crates/nsh-platform-ios/src/{native_view,text_access,state_words}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What VoiceOver and other assistive tools see. A node that only groups others is passed over; a
 * button, a link or a tab is one element, named by the text inside it, beside which only the other
 * controls in it are elements as well. UIKit's own fields and controls speak for themselves and get
 * what the app says besides. */
#import "uikit_host.h"
#include <math.h>

static BOOL plain(uint8_t role) { return role == BN_ROLE_NONE; }

/* A row or a cell that can be pressed or has a state is one element. One that only holds others is not. */
static BOOL is_row(BNView *v) {
    const BnAccess *a = &v->access;
    if (a->role == BN_ROLE_COMBOBOX) return (v->wants & BN_WANTS_PRESS) != 0;
    BOOL row = a->role == BN_ROLE_LIST_ITEM || a->role == BN_ROLE_TREE_ITEM || a->role == BN_ROLE_ROW || a->role == BN_ROLE_CELL;
    return row && (v->wants & BN_WANTS_PRESS || a->checked || a->selected || a->expanded);
}

/* What only shows something, whatever it is drawn with. */
static BOOL is_picture(BNView *v) {
    uint8_t r = v->access.role;
    return v->access.one || r == BN_ROLE_METER || r == BN_ROLE_HEADING || r == BN_ROLE_PROGRESS || (r == BN_ROLE_IMAGE && v->access_label.length);
}

/* What is one element with all that is inside. */
static BOOL folds(BNView *v) {
    uint8_t r = v->access.role;
    if (v->access.skipped) return NO;
    return r == BN_ROLE_SPIN_BUTTON || r == BN_ROLE_IMAGE_BUTTON || r == BN_ROLE_KEYBOARD_KEY || r == BN_ROLE_BUTTON || r == BN_ROLE_LINK || r == BN_ROLE_CHECKBOX || r == BN_ROLE_SWITCH || r == BN_ROLE_RADIO || r == BN_ROLE_TAB || r == BN_ROLE_MENU_ITEM
        || r == BN_ROLE_MENU_ITEM_CHECKBOX || r == BN_ROLE_MENU_ITEM_RADIO || r == BN_ROLE_OPTION || r == BN_ROLE_SLIDER || is_row(v) || is_picture(v) || (plain(r) && v->wants & BN_WANTS_PRESS);
}

/* What is an element of its own wherever it is. */
static BOOL is_control(BNView *v) { return v->edit || v->kind == BN_KIND_CONTROL || (folds(v) && !is_picture(v)); }

/* The text in a node, in the order in which it is read; with `all` also that of the controls in it. */
static void collect(BNView *v, NSMutableArray *out, BOOL all) {
    if (v.isHidden || v->access.hidden) return;
    if (v->access_label.length) { [out addObject:v->access_label]; return; }
    if (v->text) [out addObject:v->text->plain];
    for (BNView *c in bn_children(v)) if (all || !is_control(c)) collect(c, out, all);
}
static void collect_text(BNView *v, NSMutableArray *out) { collect(v, out, v->access.one); }

static NSString *joined_text(BNView *v) {
    NSMutableArray *parts = [NSMutableArray array];
    collect_text(v, parts);
    return [parts componentsJoinedByString:@" "];
}

/* The controls in a node that is one element itself. */
static void collect_controls(BNView *v, NSMutableArray *out) {
    for (BNView *c in bn_children(v)) {
        if (c.isHidden || c->access.hidden) continue;
        if (is_control(c)) [out addObject:c]; else collect_controls(c, out);
    }
}

static BOOL holds_controls(BNView *v) {
    NSMutableArray *found = [NSMutableArray array];
    if (folds(v) && !v->access.one) collect_controls(v, found);
    return found.count > 0;
}

/* Whether VoiceOver stops at the node. */
static BOOL speaks(BNView *v) {
    if (v == bn_stage || v->access.hidden || v->access.skipped || v->edit || v->kind == BN_KIND_CONTROL) return NO;
    if (v->text || folds(v)) return YES;
    /* A picture without a name is decoration, and what holds others has only its parts read out. */
    return v->access_label.length > 0 && !bn_children(v).count;
}

/* ---- words for what UIKit has no trait for ---- */

/* `now` by what BnAccess.current says, from 1. */
typedef struct { __unsafe_unretained NSString *on, *off, *mixed, *open, *closed, *invalid, *now[6]; } Words;

static Words words(void) {
    static const Words en = {
        @"checked", @"not checked", @"mixed", @"expanded", @"collapsed", @"invalid data",
        {@"current", @"current page", @"current step", @"current location", @"current date", @"current time"}};
    static const Words hans = {
        @"已选中", @"未选中", @"部分选中", @"已展开", @"已收起", @"数据无效",
        {@"当前", @"当前页面", @"当前步骤", @"当前位置", @"当前日期", @"当前时间"}};
    static const Words hant = {
        @"已選取", @"未選取", @"部分選取", @"已展開", @"已收合", @"資料無效",
        {@"目前", @"目前頁面", @"目前步驟", @"目前位置", @"目前日期", @"目前時間"}};
    static const Words ja = {
        @"チェックあり", @"チェックなし", @"一部選択", @"展開", @"折りたたみ", @"無効なデータ",
        {@"現在", @"現在のページ", @"現在のステップ", @"現在の場所", @"現在の日付", @"現在の時刻"}};
    static const Words ko = {
        @"선택됨", @"선택 안 됨", @"일부 선택됨", @"펼쳐짐", @"접힘", @"잘못된 데이터",
        {@"현재", @"현재 페이지", @"현재 단계", @"현재 위치", @"현재 날짜", @"현재 시간"}};
    /* The one of the app's own languages (CFBundleLocalizations) that the user has it in, as for UIKit's words. */
    NSString *language = NSBundle.mainBundle.preferredLocalizations.firstObject;
    NSArray<NSString *> *tag = [language.lowercaseString ?: @"en" componentsSeparatedByString:@"-"];
    if ([tag[0] isEqual:@"ja"]) return ja;
    if ([tag[0] isEqual:@"ko"]) return ko;
    if (![tag[0] isEqual:@"zh"]) return en;
    /* The script decides, and where none is given, the region. */
    if ([tag containsObject:@"hans"]) return hans;
    return [tag containsObject:@"hant"] || [tag containsObject:@"tw"] || [tag containsObject:@"hk"] || [tag containsObject:@"mo"] ? hant : hans;
}

/* A number, as a share of the way where both ends are known. */
static NSString *number_of(const BnAccess *a) {
    double way = a->max - a->min;
    if (!isfinite(way) || way <= 0) return [NSString stringWithFormat:@"%g", a->now];
    return [NSNumberFormatter localizedStringFromNumber:@((a->now - a->min) / way) numberStyle:NSNumberFormatterPercentStyle];
}

/* What more there is to say of a node: about it, how to use it, and the text of the node that describes it. */
static NSString *hint_of(BNView *v) {
    BNView *by = v->access.described_by ? bn_find(v->access.described_by) : nil;
    NSMutableArray *parts = [NSMutableArray array];
    if (v->access_more.length) [parts addObject:v->access_more];
    if (v->access_hint.length) [parts addObject:v->access_hint];
    if (by) collect_text(by, parts);
    return parts.count ? [parts componentsJoinedByString:@" "] : nil;
}

static BOOL does(BNView *v, NSString *action) {
    for (NSArray<NSString *> *a in v->access_actions) if ([a[0] isEqual:action]) return YES;
    return NO;
}

static BOOL act(BNView *v, NSString *action) {
    if (!does(v, action) || !bn_enabled(v) || !bn_reached(v)) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_ACTION, .text = action.UTF8String});
    return YES;
}

/* Whether it can be asked for more and for less. */
static BOOL steps(BNView *v) {
    const BnAccess *a = &v->access;
    if (does(v, @"increment") || does(v, @"decrement")) return YES;
    return !a->read_only && (a->role == BN_ROLE_SLIDER || a->role == BN_ROLE_SPIN_BUTTON || (a->ranged && v->wants & BN_WANTS_KEYS));
}

static NSString *value_of(BNView *v) {
    const BnAccess *a = &v->access;
    NSMutableArray<NSString *> *parts = [NSMutableArray array];
    Words w = words();
    if (v->access_value.length) [parts addObject:v->access_value];
    else if (a->ranged) [parts addObject:number_of(a)];
    if (a->checked) [parts addObject:a->checked == 3 ? w.mixed : a->checked == 2 ? w.on : w.off];
    if (a->pressed == 3) [parts addObject:w.mixed];
    if (a->expanded) [parts addObject:a->expanded == 2 ? w.open : w.closed];
    if (a->current && a->current <= 6) [parts addObject:w.now[a->current - 1]];
    if (a->invalid) [parts addObject:w.invalid];
    return parts.count ? [parts componentsJoinedByString:@", "] : nil;
}

static UIAccessibilityTraits traits_of(BNView *v) {
    const BnAccess *a = &v->access;
    UIAccessibilityTraits t = UIAccessibilityTraitNone;
    switch (a->role) {
    case BN_ROLE_BUTTON: case BN_ROLE_CHECKBOX: case BN_ROLE_RADIO: case BN_ROLE_SWITCH: case BN_ROLE_TAB: case BN_ROLE_MENU_ITEM: case BN_ROLE_MENU_ITEM_CHECKBOX: case BN_ROLE_MENU_ITEM_RADIO:
    case BN_ROLE_TREE_ITEM: case BN_ROLE_OPTION: case BN_ROLE_COMBOBOX: t = UIAccessibilityTraitButton; break;
    case BN_ROLE_IMAGE_BUTTON: t = UIAccessibilityTraitButton | UIAccessibilityTraitImage; break;
    case BN_ROLE_KEYBOARD_KEY: t = UIAccessibilityTraitKeyboardKey; break;
    case BN_ROLE_STATIC_TEXT: t = UIAccessibilityTraitStaticText; break;
    case BN_ROLE_SUMMARY: t = UIAccessibilityTraitSummaryElement; break;
    case BN_ROLE_LINK: t = UIAccessibilityTraitLink; break;
    case BN_ROLE_SEARCH: t = UIAccessibilityTraitSearchField; break;
    case BN_ROLE_IMAGE: case BN_ROLE_FIGURE: t = UIAccessibilityTraitImage; break;
    case BN_ROLE_HEADING: case BN_ROLE_COLUMN_HEADER: t = UIAccessibilityTraitHeader; break;
    case BN_ROLE_PROGRESS: case BN_ROLE_METER: case BN_ROLE_TIMER: t = UIAccessibilityTraitUpdatesFrequently; break;
    default: t = v->text ? UIAccessibilityTraitStaticText : v->kind == BN_KIND_IMAGE ? UIAccessibilityTraitImage : UIAccessibilityTraitNone; break;
    }
    if ((plain(a->role) || is_row(v)) && v->wants & BN_WANTS_PRESS && !(v->text && v->text->has_links)) t = UIAccessibilityTraitButton;
    if (a->disabled || !bn_enabled(v)) t |= UIAccessibilityTraitNotEnabled;
    if (a->selected == 2) t |= UIAccessibilityTraitSelected;
    if (steps(v)) t |= UIAccessibilityTraitAdjustable;
    if (a->pressed == 2) t |= UIAccessibilityTraitSelected;
    if (a->busy) t |= UIAccessibilityTraitUpdatesFrequently;
    return t;
}

/* ---- UIKit's own views ---- */

void bn_speak(BNView *v) {
    UIView *to = v->edit ?: v->kind == BN_KIND_CONTROL ? v->inner : nil;
    if (!to) return;
    /* Setting nothing gives UIKit's own words back. */
    to.accessibilityLabel = v->access_label.length ? v->access_label : v->hint ? v->hint->plain : nil;
    to.accessibilityHint = hint_of(v);
    to.accessibilityIdentifier = v.accessibilityIdentifier;
    if (v->kind == BN_KIND_CONTROL && v->control == BN_CHECKBOX) {
        Words w = words();
        to.accessibilityTraits = UIAccessibilityTraitButton | (bn_enabled(v) ? 0 : UIAccessibilityTraitNotEnabled);
        to.accessibilityValue = ((UIButton *)to).isSelected ? w.on : w.off;
    } else if (v->access_value.length || v->told) {
        to.accessibilityValue = v->access_value.length ? v->access_value : nil;
        v->told = v->access_value.length > 0;
    }
}

/* Fields and controls whose hint is the text of another node, which may come later or change. */
static NSHashTable<BNView *> *explained;

static NSArray<NSArray<NSString *> *> *read_actions(const BnAccess *a) {
    NSMutableArray *out = [NSMutableArray array];
    BnIn in = a->actions;
    for (int i = 0; i < a->n_actions; i++) {
        BnAction one = bn_action(&in);
        NSString *name = bn_string(one.name), *label = bn_string(one.label);
        if (name.length) [out addObject:@[name, label.length ? label : name]];
    }
    return out;
}

void bn_view_set_access(BNView *v, BnAccess a) {
    v->access_actions = read_actions(&a);
    v->access = a;
    /* The bytes behind these are gone with the buffer. */
    v->access.label = v->access.hint = v->access.value = v->access.description = v->access.test_id = (BnStr){"", 0};
    v->access.n_actions = 0;
    v->access.actions = (BnIn){0};
    v->access_label = bn_string(a.label);
    v->access_hint = bn_string(a.hint);
    v->access_value = bn_string(a.value);
    v->access_more = bn_string(a.description);
    v.accessibilityIdentifier = a.test_id.len ? bn_string(a.test_id) : nil;
    if (!explained) explained = [NSHashTable weakObjectsHashTable];
    if (a.described_by && (v->edit || v->kind == BN_KIND_CONTROL)) [explained addObject:v]; else [explained removeObject:v];
    v.accessibilityElementsHidden = a.hidden;
    bn_speak(v);
}

/* ---- messages that are read out when they change ---- */

static NSMutableOrderedSet<BNView *> *news;

/* 0 if a change in it is not read out, 1 when nothing else is said, 2 at once. */
static int urgency(BNView *v) {
    return v->access.live ? v->access.live : v->access.role == BN_ROLE_ALERT ? 2 : v->access.role == BN_ROLE_STATUS ? 1 : 0;
}

void bn_announce(NSString *s, BOOL at_once) {
    if (!s.length) return;
    NSDictionary *how = @{UIAccessibilitySpeechAttributeAnnouncementPriority: at_once ? UIAccessibilityPriorityHigh : UIAccessibilityPriorityLow};
    UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification, [[NSAttributedString alloc] initWithString:s attributes:how]);
}

void bn_text_changed(BNView *v) {
    for (; v; v = bn_parent(v)) {
        if (!urgency(v)) continue;
        if (!news) news = [NSMutableOrderedSet orderedSet];
        [news addObject:v];
        return;
    }
}

/* What was there from the start is not news, but an alert is, whenever it appears. */
void bn_read_out(uint64_t since) {
    for (BNView *v in explained.allObjects) if (v.window) bn_speak(v);
    for (BNView *v in news) {
        if (!v.window || (v->access.role != BN_ROLE_ALERT && v->born > since)) continue;
        NSMutableArray *parts = [NSMutableArray array];
        collect(v, parts, YES);
        bn_announce([parts componentsJoinedByString:@" "], urgency(v) == 2);
    }
    [news removeAllObjects];
}

/* A new overlay is where the user goes on; other views that come and go leave them where they are. */
void bn_tree_changed(BNView *opened) {
    if (!UIAccessibilityIsVoiceOverRunning()) return;
    if (opened && opened->wants & BN_MODAL) UIAccessibilityPostNotification(UIAccessibilityScreenChangedNotification, opened);
    else UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
}

/* The element that stands for a node: UIKit's own view, or one that others are beside. */
static id element_of(BNView *v) { return v->edit ?: v->kind == BN_KIND_CONTROL ? v->inner : speaks(v) && holds_controls(v) ? v.accessibilityElements.firstObject : v; }

void bn_read_from(BNView *v) { if (v) UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, element_of(v)); }

/* ---- one element ---- */

/* Behind a modal overlay there is nothing for a screen reader either. */
static NSArray *in_reach(void) {
    NSMutableArray *out = [NSMutableArray array];
    for (BNView *v in bn_children(bn_stage)) {
        if (v.isHidden || v->access.hidden) continue;
        if (v->layer_no > 0 && v->wants & BN_MODAL) [out removeAllObjects];
        [out addObject:v];
    }
    return out;
}

static NSArray *parts_of(BNView *v) {
    NSMutableArray *out = [NSMutableArray array];
    for (BNView *c in bn_children(v)) if (!c.isHidden && !c->access.hidden) [out addObject:c];
    return out;
}

/* Stands for a node that is an element and has others inside, which UIKit does not allow of a view. */
@interface BNSpoken : UIAccessibilityElement
@end
@implementation BNSpoken {
    __weak BNView *_of;
}
- (instancetype)initFor:(BNView *)v {
    if ((self = [super initWithAccessibilityContainer:v])) _of = v;
    return self;
}
- (CGRect)accessibilityFrame { BNView *v = _of; return v ? UIAccessibilityConvertFrameToScreenCoordinates(v.bounds, v) : CGRectZero; }
- (NSString *)accessibilityLabel { return _of.accessibilityLabel; }
- (NSString *)accessibilityHint { return _of.accessibilityHint; }
- (NSString *)accessibilityValue { return _of.accessibilityValue; }
- (UIAccessibilityTraits)accessibilityTraits { return _of.accessibilityTraits; }
- (NSArray<UIAccessibilityCustomAction *> *)accessibilityCustomActions { return _of.accessibilityCustomActions; }
- (BOOL)accessibilityActivate { return [_of accessibilityActivate]; }
- (void)accessibilityIncrement { [_of accessibilityIncrement]; }
- (void)accessibilityDecrement { [_of accessibilityDecrement]; }
/* The middle of a row may be a control of its own. */
- (CGPoint)accessibilityActivationPoint { CGRect r = self.accessibilityFrame; return CGPointMake(CGRectGetMinX(r) + MIN(8, r.size.width / 2), CGRectGetMidY(r)); }
@end

@implementation BNHolder (Access)
- (BOOL)isAccessibilityElement { return NO; }
- (NSArray *)accessibilityElements {
    UIView *v = self.superview;
    while (v && ![v isKindOfClass:[BNView class]]) v = v.superview;
    BNView *of = (BNView *)v;
    /* Around a scroll view there is only that. */
    if (!of || (of->holder && self != of->holder)) return self.subviews;
    return parts_of(of);
}
@end

@implementation BNView (Access)
- (BOOL)isAccessibilityElement { return speaks(self) && !holds_controls(self); }
- (NSArray *)accessibilityElements {
    if (self == bn_stage) return in_reach();
    if (access.hidden) return @[];
    if (inner && !holder) return @[inner];
    if (wrap) return @[wrap];
    if (!speaks(self)) return parts_of(self);
    if (access.one) return nil;
    NSMutableArray *out = [NSMutableArray array];
    collect_controls(self, out);
    if (!out.count) return nil;
    if (!spoken) spoken = [[BNSpoken alloc] initFor:self];
    [out insertObject:spoken atIndex:0];
    return out;
}
- (UIAccessibilityContainerType)accessibilityContainerType {
    switch (access.role) {
    case BN_ROLE_TABLE: case BN_ROLE_GRID: return UIAccessibilityContainerTypeDataTable;
    case BN_ROLE_LIST: case BN_ROLE_LISTBOX: case BN_ROLE_TREE: return UIAccessibilityContainerTypeList;
    case BN_ROLE_NAVIGATION: case BN_ROLE_REGION: case BN_ROLE_FORM: return UIAccessibilityContainerTypeLandmark;
    default: return access_label.length ? UIAccessibilityContainerTypeSemanticGroup : UIAccessibilityContainerTypeNone;
    }
}
- (BOOL)accessibilityViewIsModal { return layer_no > 0 && wants & BN_MODAL; }
- (NSString *)accessibilityLabel {
    if (access_label.length) return access_label;
    if (text && !folds(self)) return text->plain;
    NSString *s = folds(self) ? joined_text(self) : nil;
    return s.length ? s : nil;
}
- (NSString *)accessibilityHint { return hint_of(self); }
- (NSString *)accessibilityValue { return value_of(self); }
- (UIAccessibilityTraits)accessibilityTraits { return traits_of(self); }

/* The links in a text, each as its address and what is written there. */
- (NSArray<NSArray<NSString *> *> *)links {
    NSMutableArray *out = [NSMutableArray array];
    [text eachLink:^(NSString *link, NSString *words) { [out addObject:@[link, words]]; }];
    return out;
}
- (BOOL)accessibilityActivate {
    if (!bn_enabled(self) || !bn_reached(self)) return NO;
    if (act(self, @"activate")) return YES;
    NSArray<NSArray<NSString *> *> *all = [self links];
    return all.count == 1 ? bn_press_link(self, all[0][0]) : bn_press(self);
}
/* One of several links, or the menu of a node, is chosen from what VoiceOver offers besides. */
- (NSArray<UIAccessibilityCustomAction *> *)accessibilityCustomActions {
    static NSString *const gestures[] = {@"activate", @"increment", @"decrement", @"escape", @"magicTap"};
    NSMutableArray *out = [NSMutableArray array];
    __weak BNView *me = self;
    for (NSArray<NSString *> *one in access_actions) {
        NSString *name = one[0];
        BOOL gesture = NO;
        for (size_t i = 0; i < sizeof gestures / sizeof *gestures; i++) if ([name isEqual:gestures[i]]) gesture = YES;
        if (gesture) continue;
        [out addObject:[[UIAccessibilityCustomAction alloc] initWithName:one[1] actionHandler:^BOOL(UIAccessibilityCustomAction *a) {
            (void)a;
            BNView *v = me;
            return v && act(v, name);
        }]];
    }
    NSArray<NSArray<NSString *> *> *all = [self links];
    for (NSArray<NSString *> *l in all.count > 1 ? all : @[]) {
        NSString *address = l[0];
        [out addObject:[[UIAccessibilityCustomAction alloc] initWithName:l[1] actionHandler:^BOOL(UIAccessibilityCustomAction *a) {
            (void)a;
            BNView *v = me;
            return v && bn_enabled(v) && bn_reached(v) && bn_press_link(v, address);
        }]];
    }
    /* That of a node around it which is no element itself, too. */
    BNView *around = self;
    while (around && !(around->wants & BN_WANTS_CONTEXT)) {
        around = bn_parent(around);
        if (around && speaks(around)) around = nil;
    }
    if (around) {
        [out addObject:[[UIAccessibilityCustomAction alloc] initWithName:bn_word(@"More") actionHandler:^BOOL(UIAccessibilityCustomAction *a) {
            (void)a;
            BNView *v = me;
            return v && bn_enabled(v) && bn_reached(v) && bn_open_context(v);
        }]];
    }
    return out.count ? out : nil;
}
- (void)step:(NSString *)name {
    if (!bn_enabled(self) || !bn_reached(self)) return;
    NSString *key = [NSString stringWithFormat:@"%@\x1f\x1f%@\x1f", name, name];
    bn_say(self, (BnEvent){.kind = BN_EV_KEY, .a = 1, .text = key.UTF8String});
    bn_say(self, (BnEvent){.kind = BN_EV_KEY, .text = key.UTF8String});
}
- (void)accessibilityIncrement { if (!act(self, @"increment")) [self step:@"ArrowUp"]; }
- (void)accessibilityDecrement { if (!act(self, @"decrement")) [self step:@"ArrowDown"]; }
/* Two fingers that draw a Z close what is open. */
- (BOOL)accessibilityPerformEscape {
    for (BNView *v = self; v; v = bn_parent(v)) if (act(v, @"escape")) return YES;
    BNView *over = bn_top_overlay();
    if (!over) return bn_go_back();
    bn_say(over, (BnEvent){.kind = BN_EV_DISMISS});
    return YES;
}
/* Two taps with two fingers do the most likely thing: play, stop, take a picture. */
- (BOOL)accessibilityPerformMagicTap {
    for (BNView *v = self; v; v = bn_parent(v)) if (act(v, @"magicTap")) return YES;
    return NO;
}
@end
