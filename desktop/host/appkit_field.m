// Ported from nsh crates/nsh-platform-macos/src/{text_input,native}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* AppKit's own text fields, text views and controls, without frames of their own where the node
 * draws one. What the app changes here never comes back as an event: AppKit reports only what the
 * user does, and `silent` covers the rest. */
#import "appkit_host.h"
#include <math.h>

/* ---- limits on typing ---- */

static NSUInteger count_letters(NSString *s) { return [s lengthOfBytesUsingEncoding:NSUTF32LittleEndianStringEncoding] / 4; }

static NSString *first_letters(NSString *s, NSUInteger n) {
    NSUInteger at = 0;
    while (at < s.length && n > 0) {
        NSRange r = [s rangeOfComposedCharacterSequenceAtIndex:at];
        NSUInteger k = count_letters([s substringWithRange:r]);
        if (k > n) break;
        n -= k;
        at = NSMaxRange(r);
    }
    return [s substringToIndex:at];
}

/* What of `s` may replace `range`, or nil if all of it may. */
static NSString *allowed(NSString *old, NSRange range, NSString *s, uint32_t most, BOOL one_line) {
    NSString *t = s;
    if (one_line && [t rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location != NSNotFound) {
        t = [[t componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet] componentsJoinedByString:@" "];
    }
    if (most) {
        NSUInteger kept = count_letters(old) - count_letters([old substringWithRange:range]);
        NSUInteger room = most > kept ? most - kept : 0;
        if (count_letters(t) > room) t = first_letters(t, room);
    }
    return [t isEqualToString:s] ? nil : t;
}

static BOOL marking; /* an input method shows something, which no limit cuts: it would end the composing */

static BOOL may_change(NSTextView *t, NSRange range, NSString *s, uint32_t most, BOOL one_line) {
    /* An input method is still at work: what it ends with is looked at then. */
    if (!s || marking || t.hasMarkedText) return YES;
    NSString *part = allowed(t.string, range, s, most, one_line);
    if (!part) return YES;
    if (part.length && [t shouldChangeTextInRange:range replacementString:part]) {
        [t replaceCharactersInRange:range withString:part];
        [t didChangeText];
    }
    return NO;
}

static BOOL same(id a, id b) { return a == b || [a isEqual:b]; }

/* ---- the views ---- */

/* A field is asked about every change to its text, whether or not AppKit's own fields answer. */
@interface NSTextField (Asked)
- (BOOL)textView:(NSTextView *)t shouldChangeTextInRange:(NSRange)r replacementString:(NSString *)s;
- (void)textViewDidChangeSelection:(NSNotification *)note;
@end
static void selection_changed(BNView *v);
static void select_all_if_asked(BNView *v, NSEvent *e);
static void as_the_user(BNView *v, void (^what)(void));

#ifdef GNUSTEP
/* It puts the editor into a gray view. */
#define CLEAR_EDITOR - (void)didAddSubview:(NSView *)s { if ([s isKindOfClass:[NSClipView class]]) ((NSClipView *)s).drawsBackground = NO; }
#else
#define CLEAR_EDITOR
#endif

#define FIELD_BODY \
    CLEAR_EDITOR \
    - (BOOL)textView:(NSTextView *)t shouldChangeTextInRange:(NSRange)r replacementString:(NSString *)s { \
        BNView *v = bn_owner(self); \
        if ([self.superclass instancesRespondToSelector:_cmd] && ![super textView:t shouldChangeTextInRange:r replacementString:s]) return NO; \
        /* Its text is edited in a view of AppKit's own, which does not tell what is typed. */ \
        if (v && s && !v->silent && [self isKindOfClass:[NSSecureTextField class]]) bn_say_typing(v, s.length ? s : @"Backspace"); \
        return !v || may_change(t, r, s, v->max_len, YES); \
    } \
    - (void)textViewDidChangeSelection:(NSNotification *)note { \
        if ([self.superclass instancesRespondToSelector:_cmd]) [super textViewDidChangeSelection:note]; \
        selection_changed(bn_owner(self)); \
    } \
    - (BOOL)accessibilityPerformIncrement { return bn_ask_for_more(bn_owner(self), YES); } \
    - (BOOL)accessibilityPerformDecrement { return bn_ask_for_more(bn_owner(self), NO); } \
    - (BOOL)isAccessibilitySelectorAllowed:(SEL)s { \
        BNView *v = bn_owner(self); \
        if (sel_isEqual(s, @selector(accessibilityPerformIncrement)) || sel_isEqual(s, @selector(accessibilityPerformDecrement))) return v && v->access.ranged && !v->read_only; \
        return [super isAccessibilitySelectorAllowed:s]; \
    } \
    - (void)mouseDown:(NSEvent *)e { \
        [super mouseDown:e]; \
        select_all_if_asked(bn_owner(self), e); \
    }

@interface BNField : NSTextField
@end
@implementation BNField
+ (Class)cellClass { return bn_field_cell(NO); }
FIELD_BODY
@end
@interface BNSecret : NSSecureTextField
@end
@implementation BNSecret
+ (Class)cellClass { return bn_field_cell(YES); }
FIELD_BODY
@end

/* The text view of a node, and the one that a window lends to its fields. */
@interface BNArea : NSTextView
@end
static BOOL inserting; /* a text is on its way in that was told, or that the app puts there */
@implementation BNArea
/* AppKit does not see transforms: the window of an input method would open beside the text. */
- (NSRect)firstRectForCharacterRange:(NSRange)r actualRange:(NSRangePointer)a {
#ifdef GNUSTEP
    if (a) *a = r;
    /* It answers in its own space. */
    NSRect at = [self.window convertRectToScreen:[self convertRect:[super firstRectForCharacterRange:r] toView:nil]];
#else
    NSRect at = [super firstRectForCharacterRange:r actualRange:a];
#endif
    BNView *v = bn_owner(self);
    return v && bn_is_bent(v) ? bn_on_screen(v, [v convertRect:[self.window convertRectFromScreen:at] fromView:nil]) : at;
}
- (void)mouseDown:(NSEvent *)e {
    [super mouseDown:e];
    select_all_if_asked(bn_owner(self), e);
}
/* What is typed goes through these, from a key or an input method, before the text changes. */
- (void)typed:(id)s by:(void (^)(void))insert {
    BNView *v = bn_owner(self);
    BOOL was = inserting;
    if (!inserting && v && !v->silent) bn_say_typing(v, [s isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)s string] : s);
    BOOL composed = self.hasMarkedText;
    inserting = YES;
    insert();
    inserting = was;
    if (composed) [self marked];
}
/* AppKit says nothing of a text that an input method only shows, nor of one that it leaves as it is. */
- (void)marked {
    BNView *v = bn_owner(self);
    if (v && !inserting) bn_edited(v);
}
- (void)marks:(void (^)(void))change {
    BOOL was = inserting;
    inserting = marking = YES;
    change();
    inserting = was;
    marking = NO;
    [self marked];
}
#ifdef GNUSTEP
- (void)setMarkedText:(id)s selectedRange:(NSRange)part { [self marks:^{ [super setMarkedText:s selectedRange:part]; }]; }
#else
- (void)setMarkedText:(id)s selectedRange:(NSRange)part replacementRange:(NSRange)r { [self marks:^{ [super setMarkedText:s selectedRange:part replacementRange:r]; }]; }
#endif
- (void)unmarkText {
    BOOL composed = self.hasMarkedText;
    [super unmarkText];
    if (composed) [self marked];
}
/* What is being composed when the focus goes stays as it is. */
- (BOOL)resignFirstResponder {
    BNView *v = bn_owner(self);
    if (v && !v->silent && self.hasMarkedText) {
        as_the_user(v, ^{
            [self unmarkText];
#ifndef GNUSTEP
            [self.inputContext discardMarkedText];
#endif
        });
    }
    return [super resignFirstResponder];
}
- (void)insertText:(id)s replacementRange:(NSRange)r { [self typed:s by:^{ [super insertText:s replacementRange:r]; }]; }
#ifdef GNUSTEP
/* Its keys come in here. */
- (void)insertText:(id)s { [self typed:s by:^{ [super insertText:s]; }]; }
#endif
- (void)doCommandBySelector:(SEL)s {
    BNView *v = bn_owner(self);
    NSEvent *e = bn_event();
    if (v && e.type == NSEventTypeKeyDown && !(e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl))) bn_say_typing(v, bn_key_name(e));
    /* What it types is told with that. */
    BOOL was = inserting;
    inserting = YES;
    [super doCommandBySelector:s];
    inserting = was;
}
/* More than text may be pasted, for who wants to hear of it. */
- (BOOL)hears:(NSPasteboard *)board {
    BNView *v = bn_owner(self);
    if (!v || !self.isEditable || !(v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE))) return NO;
    NSString *all = bn_goods_in(board, v->typing.paste_most);
    if (all) bn_say(v, (BnEvent){.kind = BN_EV_PASTED, .text = all});
    return (v->typing.tells & BN_HOLDS_PASTE) != 0;
}
- (void)paste:(id)sender { if (![self hears:NSPasteboard.generalPasteboard]) [super paste:sender]; }
- (void)pasteAsPlainText:(id)sender { if (![self hears:NSPasteboard.generalPasteboard]) [super pasteAsPlainText:sender]; }
- (void)pasteAsRichText:(id)sender { [self pasteAsPlainText:sender]; }
/* AppKit offers to paste only what the text can take in. */
- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)i {
    BNView *v = bn_owner(self);
    if (i.action && sel_isEqual(i.action, @selector(paste:)) && v && self.isEditable && v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE)) return NSPasteboard.generalPasteboard.types.count > 0;
    return [super validateUserInterfaceItem:i];
}
- (NSMenu *)menuForEvent:(NSEvent *)e {
    NSMenu *m = [super menuForEvent:e];
    BNView *v = bn_owner(self);
    if (!m || !v || !v->menu.count) return m;
    m = [m copy]; /* AppKit keeps its own */
    bn_add_own_items(m, v);
    return m;
}
@end

/* A password is edited in a view of AppKit's own. */
NSText *bn_line_editor(NSText *made, id field) {
    if (![field isKindOfClass:[BNField class]]) return nil;
    if (made) return made;
    BNArea *t = [[BNArea alloc] initWithFrame:NSZeroRect];
    t.fieldEditor = YES;
    return t;
}

/* Where the pointer is in a part of `v`, also if AppKit does not know. */
static NSPoint point_in(NSView *part, BNView *v, NSEvent *e) { return v ? [part convertPoint:bn_local(v, e.locationInWindow) fromView:v] : [part convertPoint:e.locationInWindow fromView:nil]; }

/* AppKit follows the knob in a loop of its own, and the app would hear of it only at the end. */
@interface BNSlider : NSSlider {
    double _left, _right, _grab;
}
@end
@implementation BNSlider
- (double)knob { return NSMinX([(NSSliderCell *)self.cell knobRectFlipped:self.isFlipped]); }
- (void)mouseDown:(NSEvent *)e {
    if (!self.isEnabled) return;
    double was = self.doubleValue, x = point_in(self, bn_owner(self), e).x;
    double at = self.knob, wide = [(NSSliderCell *)self.cell knobRectFlipped:self.isFlipped].size.width;
    self.doubleValue = self.minValue;
    _left = self.knob;
    self.doubleValue = self.maxValue;
    _right = self.knob;
    self.doubleValue = was;
    _grab = x >= at && x <= at + wide ? x - at : wide / 2;
    [self mouseDragged:e];
}
- (void)mouseDragged:(NSEvent *)e {
    if (!self.isEnabled || _right == _left) return;
    double part = (point_in(self, bn_owner(self), e).x - _grab - _left) / (_right - _left);
    double value = self.minValue + MAX(0, MIN(part, 1)) * (self.maxValue - self.minValue);
    if (value == self.doubleValue) return;
    self.doubleValue = value;
    [self sendAction:self.action to:self.target];
}
- (void)mouseUp:(NSEvent *)e { (void)e; }
@end

/* What turns by itself is kept by what turns it. */
void bn_hold_still(BNView *v) {
    if ([v->inner isKindOfClass:[NSProgressIndicator class]]) [(NSProgressIndicator *)v->inner stopAnimation:nil];
}

static void set_inner(BNView *v, NSView *inner) {
    BOOL was = v->silent;
    v->silent = YES;
    if (v->inner && bn_owner(v.window.firstResponder) == v) [v.window makeFirstResponder:nil];
    bn_hold_still(v);
    [v->inner removeFromSuperview];
    v->silent = was;
    v->inner = inner;
    v->edit = nil;
    v->told = 0;
    if (inner) [v addSubview:inner positioned:NSWindowBelow relativeTo:v.subviews.firstObject];
}

/* ---- text ---- */

static NSTextField *field_of(BNView *v) { return [v->edit isKindOfClass:[NSTextField class]] ? (NSTextField *)v->edit : nil; }
static BNArea *area_of(BNView *v) { return [v->edit isKindOfClass:[BNArea class]] ? (BNArea *)v->edit : nil; }
/* What does the editing: the window's field editor while a field has the focus. */
static NSTextView *editor_of(BNView *v) { return area_of(v) ?: (NSTextView *)field_of(v).currentEditor; }

/* What an input method shows while it is at work does not belong to the text yet. */
NSString *bn_field_text(BNView *v) {
    NSTextView *t = editor_of(v);
    if (!t) return field_of(v).stringValue ?: @"";
    return t.hasMarkedText ? [t.string stringByReplacingCharactersInRange:t.markedRange withString:@""] : [t.string copy];
}

BOOL bn_shows_hint(BNView *v) {
    NSTextView *t = editor_of(v);
    return v->hint && !v->composing && !(t ? t.string.length : field_of(v).stringValue.length);
}

NSRange bn_field_caret(BNView *v) {
    NSTextView *t = editor_of(v);
    return t ? t.selectedRange : v->caret;
}

/* A place in `s`, not between the two halves of a letter. */
static NSUInteger place_in(NSUInteger at, NSString *s) {
    if (at >= s.length) return s.length;
    return at && ([s characterAtIndex:at] & 0xfc00) == 0xdc00 && ([s characterAtIndex:at - 1] & 0xfc00) == 0xd800 ? at - 1 : at;
}

static NSRange within(NSRange r, NSString *s) {
    NSUInteger from = place_in(r.location, s), to = place_in(NSMaxRange(r), s);
    return NSMakeRange(from, to - from);
}

static NSTextAlignment alignment(uint8_t a) {
    if (a == BN_ALIGN_CENTER || a == BN_ALIGN_JUSTIFY) return a == BN_ALIGN_CENTER ? NSTextAlignmentCenter : NSTextAlignmentJustified;
    return (a == BN_ALIGN_END) != bn_is_rtl() ? NSTextAlignmentRight : NSTextAlignmentLeft;
}

/* Offsets are in bytes. */
static void say_selection(BNView *v) {
    if (!(v->wants & BN_WANTS_SELECT)) return;
    NSString *s = bn_field_text(v);
    NSRange r = within(bn_field_caret(v), s);
    NSUInteger from = [[s substringToIndex:r.location] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    bn_say(v, (BnEvent){.kind = BN_EV_SELECT, .a = (double)from, .b = (double)(from + [[s substringWithRange:r] lengthOfBytesUsingEncoding:NSUTF8StringEncoding])});
}

static void selection_changed(BNView *v) {
    if (!v || v->silent || bn_applying || !(v->wants & BN_WANTS_SELECT) || editor_of(v).hasMarkedText) return;
    /* In the middle of a change: text_changed tells of both. */
    if ([bn_field_text(v) isEqual:v->known]) say_selection(v);
}

void bn_say_typing(BNView *v, NSString *what) {
    if ([what isEqual:@"\n"] || [what isEqual:@"\r"]) what = @"Enter";
    if (v->typing.tells & BN_TELLS_TYPING && what.length) bn_say(v, (BnEvent){.kind = BN_EV_TYPING, .text = what});
}

static void say_composing(BNView *v, NSString *s) {
    if (!(v->typing.tells & BN_TELLS_COMPOSING) || (s.length ? [s isEqual:v->told_composing] : !v->told_composing)) return;
    v->told_composing = s.length ? [s copy] : nil;
    bn_say(v, (BnEvent){.kind = BN_EV_COMPOSING, .text = s ?: @""});
}

static NSString *composed(NSTextView *t) { return t.hasMarkedText && NSMaxRange(t.markedRange) <= t.string.length ? [t.string substringWithRange:t.markedRange] : @""; }

/* Whether the letter there goes on to the left. */
static BOOL runs_left(NSLayoutManager *m, NSUInteger glyph) {
#ifdef GNUSTEP
    (void)m, (void)glyph;
    return NO; /* it writes everything from the left */
#else
    unsigned char level = 0;
    [m getGlyphsInRange:NSMakeRange(glyph, 1) glyphs:NULL properties:NULL characterIndexes:NULL bidiLevels:&level];
    return level & 1;
#endif
}

/* Where the caret stands in the space of the view: at the end of what is selected, as on every host. */
static NSRect caret_in(BNView *v, NSTextView *t) {
    NSLayoutManager *m = t.layoutManager;
    NSUInteger at = NSMaxRange(t.selectedRange), all = t.string.length;
    NSPoint from = t.textContainerOrigin;
    double high = bn_line_height(t.font ?: [NSFont systemFontOfSize:0]);
    NSRect r = NSMakeRect(0, 0, 0, high);
    [m ensureLayoutForTextContainer:t.textContainer];
    if (at < all) {
        NSRange g = [m glyphRangeForCharacterRange:NSMakeRange(at, 1) actualCharacterRange:NULL];
        r = [m boundingRectForGlyphRange:g inTextContainer:t.textContainer];
        /* What is written from the right begins there. */
        if (g.length && runs_left(m, g.location)) r.origin.x = NSMaxX(r);
    } else if (all && [t.string characterAtIndex:all - 1] != '\n') {
        NSRange g = [m glyphRangeForCharacterRange:NSMakeRange(all - 1, 1) actualCharacterRange:NULL];
        r = [m boundingRectForGlyphRange:g inTextContainer:t.textContainer];
        if (!g.length || !runs_left(m, g.location)) r.origin.x = NSMaxX(r);
    } else if (!NSIsEmptyRect(m.extraLineFragmentRect)) {
        r = m.extraLineFragmentRect;
        r.size.height = MAX(r.size.height, 1);
    } else if (all) {
        r.origin.y = NSMaxY([m usedRectForTextContainer:t.textContainer]);
    }
    r.size.width = 1;
    return [v convertRect:NSOffsetRect(r, from.x, from.y) fromView:t];
}

/* Typing, scrolling and a new size all move it, so it is looked at once they are over. */
static void say_caret(void) {
    BNView *v = bn_focused();
    if (!v || !v->edit || !(v->typing.tells & BN_TELLS_CARET)) return;
    NSTextView *t = editor_of(v);
    if (!t) return;
    NSRect r = caret_in(v, t);
    if (NSEqualRects(r, v->told_caret)) return;
    v->told_caret = r;
    bn_say(v, (BnEvent){.kind = BN_EV_CARET, .a = r.origin.x, .b = r.origin.y, .c = r.size.width, .d = r.size.height});
}

/* After the first press on a field, which has given it the focus already before the field hears of it. */
static void select_all_if_asked(BNView *v, NSEvent *e) {
    BOOL plain = e.clickCount == 1 && !(e.modifierFlags & (NSEventModifierFlagShift | NSEventModifierFlagControl));
    NSTextView *t = v && v != bn_focused_before() && plain && v->typing.select_on_focus ? editor_of(v) : nil;
    /* Who has selected something with the first press means that. */
    if (t && !t.selectedRange.length) t.selectedRange = NSMakeRange(0, t.string.length);
}

/* What an input method ends with is not cut while it is at work. */
static void keep_length(BNView *v, NSTextView *t) {
    NSUInteger most = MAX(v->max_len, count_letters(v->known)), all = count_letters(t.string);
    if (!v->max_len || all <= most) return;
    NSString *s = t.string;
    NSUInteger to = place_in(NSMaxRange(t.selectedRange), s), from = to;
    while (from > 0 && all - count_letters([s substringWithRange:NSMakeRange(from, to - from)]) > most) from = [s rangeOfComposedCharacterSequenceAtIndex:from - 1].location;
    v->silent = YES;
    [t replaceCharactersInRange:NSMakeRange(from, to - from) withString:@""];
    t.selectedRange = NSMakeRange(from, 0);
    v->silent = NO;
}

/* Also when AppKit undoes something. An input method that is given up leaves the text as it was. */
void bn_edited(BNView *v) {
    NSTextView *t = editor_of(v);
    if (!v->edit || v->silent) return;
    if (v->hint) bn_view_change(v, YES);
    if (t.hasMarkedText) { say_composing(v, composed(t)); return; }
    if (t) keep_length(v, t);
    if (t) v->caret = t.selectedRange;
    NSString *s = bn_field_text(v);
    /* Its end comes after the text that it leaves, as in a browser. */
    if ([s isEqual:v->known]) { say_composing(v, nil); return; }
    v->known = s;
    /* What the app wanted before it hears of this is out of date. */
    v->held = nil;
    bn_say(v, (BnEvent){.kind = BN_EV_TEXT, .text = s});
    say_composing(v, nil);
    say_selection(v);
}

/* What a plain field cannot say of itself: spacing and lines through the letters. */
static NSDictionary *extras(BnTextStyle t) {
    NSMutableDictionary *a = [NSMutableDictionary dictionary];
    if (t.spacing != 0) a[NSKernAttributeName] = @(t.spacing);
    if (t.decoration & 1) a[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
    if (t.decoration & 2) a[NSStrikethroughStyleAttributeName] = @(NSUnderlineStyleSingle);
    return a.count ? a : nil;
}

static NSColor *caret_color(BNView *v, NSColor *ink) { return v->typing.hide_caret ? NSColor.clearColor : v->typing.caret ? bn_ns_color(v->typing.caret) : ink; }

/* What AppKit may do to what is typed by itself. A field says yes or no; one that says nothing has it as the user has set it
 * for the whole system if it holds words, and no field changes an address or a number. */
static void set_helpers(BNView *v, NSTextView *t, BOOL prose) {
#ifdef GNUSTEP
    BOOL quotes = YES, dashes = YES, replaces = YES; /* it has only the switches */
#else
    BOOL quotes = NSSpellChecker.automaticQuoteSubstitutionEnabled, dashes = NSSpellChecker.automaticDashSubstitutionEnabled, replaces = NSSpellChecker.automaticTextReplacementEnabled;
    BOOL corrects = v->typing.correct == 2 || (v->typing.correct == 0 && prose && NSSpellChecker.automaticSpellingCorrectionEnabled);
    BOOL marks = v->typing.spelling == 2 || (v->typing.spelling == 0 && prose && area_of(v) != nil);
    if (v->typing.secret) corrects = marks = NO;
    if (t.isAutomaticSpellingCorrectionEnabled != corrects) t.automaticSpellingCorrectionEnabled = corrects;
    if (t.isContinuousSpellCheckingEnabled != marks) t.continuousSpellCheckingEnabled = marks;
#endif
    BOOL on = !v->typing.secret && (v->typing.correct == 2 || (v->typing.correct == 0 && prose));
    t.automaticQuoteSubstitutionEnabled = on && quotes;
    t.automaticDashSubstitutionEnabled = on && dashes;
    t.automaticTextReplacementEnabled = on && replaces;
    /* The rest is as AppKit had it at first. */
    static NSDictionary *plain;
    if (!plain) plain = [NSTextView new].selectedTextAttributes ?: @{};
    NSMutableDictionary *chosen = [plain mutableCopy];
    if (v->typing.selection) chosen[NSBackgroundColorAttributeName] = bn_ns_color(v->typing.selection);
    if (![chosen isEqual:t.selectedTextAttributes]) t.selectedTextAttributes = chosen;
}

static void dress_editor(BNView *v) {
    NSTextView *t = field_of(v) ? editor_of(v) : nil;
    /* The window lends the same one to every field, as the last left it. */
    if (t) {
        t.insertionPointColor = caret_color(v, field_of(v).textColor);
        if (!t.allowsUndo) t.allowsUndo = YES;
        set_helpers(v, t, v->prose);
    }
    if (!t || !v->extras || t.hasMarkedText) return;
    [t.textStorage addAttributes:v->extras range:NSMakeRange(0, t.textStorage.length)];
    NSMutableDictionary *next = [t.typingAttributes mutableCopy];
    [next addEntriesFromDictionary:v->extras];
    t.typingAttributes = next;
}

static NSAttributedString *styled(BNView *v, NSTextField *f, NSString *s) {
    NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
    p.alignment = f.alignment;
    p.lineBreakMode = NSLineBreakByClipping;
    NSMutableDictionary *a = [v->extras mutableCopy];
    a[NSFontAttributeName] = f.font;
    a[NSForegroundColorAttributeName] = f.textColor;
    a[NSParagraphStyleAttributeName] = p;
    return [[NSAttributedString alloc] initWithString:s attributes:a];
}

static NSHashTable<BNView *> *waiting; /* fields with a text in `held` */

/* The app's text, unless the user is ahead of it: then the app answers that next. While an input
 * method is at work, a new text would end that. */
static void put_text(BNView *v, NSString *s) {
    NSTextView *t = editor_of(v);
    if (bn_is_waiting(v, BN_EV_TEXT)) s = v->known;
    v->held = nil;
    if (v->composing || t.hasMarkedText) {
        if (!waiting) waiting = [NSHashTable weakObjectsHashTable];
        [waiting addObject:v];
        v->held = s;
        return;
    }
    v->known = s;
    if ([bn_field_text(v) isEqualToString:s]) return;
    NSRange at = bn_field_caret(v);
    if (t) {
        t.string = s;
        t.selectedRange = within(NSMakeRange(NSMaxRange(at), 0), s);
        /* What can be undone is about the text before. */
        if (t.textStorage) [t.undoManager removeAllActionsWithTarget:t.textStorage];
        dress_editor(v);
    } else if (v->extras) {
        field_of(v).attributedStringValue = styled(v, field_of(v), s);
    } else {
        field_of(v).stringValue = s;
    }
    v->caret = within(NSMakeRange(NSMaxRange(at), 0), s);
}

void bn_edits_settle(void) {
    say_caret();
    for (BNView *v in waiting.allObjects) {
        if (v->composing || editor_of(v).hasMarkedText) continue;
        [waiting removeObject:v];
        if (!v->held) continue;
        v->silent = YES;
        put_text(v, v->held);
        v->silent = NO;
        if (v->hint) bn_view_change(v, YES);
    }
}

void bn_compose(BNView *v, NSString *s) {
    v->composing = s.length > 0;
    say_composing(v, s);
    if (v->hint) bn_view_change(v, YES);
}

#ifndef GNUSTEP
/* What the system may fill in. */
static NSString *content_type(uint8_t fill) {
    if (@available(macOS 11.0, *)) {
        if (fill == BN_FILL_USERNAME) return NSTextContentTypeUsername;
        if (fill == BN_FILL_PASSWORD) return NSTextContentTypePassword;
        if (fill == BN_FILL_ONE_TIME_CODE) return NSTextContentTypeOneTimeCode;
    }
    if (@available(macOS 14.0, *)) {
        switch (fill) {
        case BN_FILL_NEW_PASSWORD: return NSTextContentTypeNewPassword;
        case BN_FILL_NAME: return NSTextContentTypeName;
        case BN_FILL_GIVEN_NAME: return NSTextContentTypeGivenName;
        case BN_FILL_FAMILY_NAME: return NSTextContentTypeFamilyName;
        case BN_FILL_NICKNAME: return NSTextContentTypeNickname;
        case BN_FILL_EMAIL: return NSTextContentTypeEmailAddress;
        case BN_FILL_PHONE: return NSTextContentTypeTelephoneNumber;
        case BN_FILL_ORGANIZATION: return NSTextContentTypeOrganizationName;
        case BN_FILL_JOB_TITLE: return NSTextContentTypeJobTitle;
        case BN_FILL_STREET_ADDRESS: return NSTextContentTypeFullStreetAddress;
        case BN_FILL_CITY: return NSTextContentTypeAddressCity;
        case BN_FILL_REGION: return NSTextContentTypeAddressState;
        case BN_FILL_POSTAL_CODE: return NSTextContentTypePostalCode;
        case BN_FILL_COUNTRY: return NSTextContentTypeCountryName;
        case BN_FILL_CARD_NAME: return NSTextContentTypeCreditCardName;
        case BN_FILL_CARD_NUMBER: return NSTextContentTypeCreditCardNumber;
        case BN_FILL_CARD_EXPIRY: return NSTextContentTypeCreditCardExpiration;
        case BN_FILL_CARD_CODE: return NSTextContentTypeCreditCardSecurityCode;
        case BN_FILL_BIRTHDAY: return NSTextContentTypeBirthdate;
        case BN_FILL_URL: return NSTextContentTypeURL;
        default: break;
        }
    }
    return nil;
}
#endif

void bn_dress(BNView *v) {
    BNArea *t = area_of(v);
    NSTextField *f = field_of(v);
    dress_editor(v);
    if (t) {
        NSColor *ink = t.typingAttributes[NSForegroundColorAttributeName];
        t.insertionPointColor = caret_color(v, ink ?: NSColor.labelColor);
        set_helpers(v, t, v->prose);
    }
#ifndef GNUSTEP
    if (f) {
        BOOL completes = v->typing.correct == 2 || (v->typing.correct == 0 && v->prose);
        if (f.isAutomaticTextCompletionEnabled != completes) f.automaticTextCompletionEnabled = completes;
    }
    if (@available(macOS 11.0, *)) {
        NSString *kind = content_type(v->typing.autofill);
        if (f && !same(f.contentType, kind)) f.contentType = kind;
        if (t && !same(t.contentType, kind)) t.contentType = kind;
    }
#else
    (void)f;
#endif
}

/* Puts the caret back into a field whose editing ended because it was changed. */
static void edit_again(BNView *v, NSRange at) {
    BOOL focused = v->focused;
    [v.window makeFirstResponder:v->edit];
    editor_of(v).selectedRange = within(at, bn_field_text(v));
    dress_editor(v);
    v->focused = focused;
}

static void set_line(BNView *v, const BnField *f) {
    BOOL secret = f->purpose == 1;
    NSTextField *t = field_of(v);
    NSRange at = bn_field_caret(v);
    if (!t || [t isKindOfClass:[NSSecureTextField class]] != secret) {
        /* Showing a password swaps the field under the user's hands. */
        BOOL focused = v->focused;
        t = secret ? [BNSecret new] : [BNField new];
        t.bezeled = NO;
        t.bordered = NO;
        t.drawsBackground = NO;
        t.focusRingType = NSFocusRingTypeNone;
        t.selectable = YES;
        NSTextFieldCell *cell = t.cell;
        cell.scrollable = YES;
        cell.wraps = NO;
        cell.lineBreakMode = NSLineBreakByClipping;
        set_inner(v, t);
        v->focused = focused;
        v->edit = t;
        v->caret = at;
        t.delegate = v;
    }
    /* Setting any of these may end the editing, so only what is new is set. */
    NSColor *ink = f->style.color ? bn_ns_color(f->style.color) : NSColor.labelColor;
    NSFont *font = bn_font(f->style);
    NSTextAlignment align = alignment(f->align);
    if (!same(t.font, font)) t.font = font;
    if (!same(t.textColor, ink)) t.textColor = ink;
    if (t.alignment != align) t.alignment = align;
    if (t.isEditable != !f->read_only) { t.editable = !f->read_only; t.selectable = YES; }
    v->prose = f->purpose == 0 || f->purpose == 6;
    v->extras = extras(f->style);
    NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
    p.alignment = align;
    p.lineBreakMode = NSLineBreakByTruncatingTail;
    NSString *hint = bn_string(f->hint);
    NSColor *hint_ink = f->hint_color ? bn_ns_color(f->hint_color) : NSColor.placeholderTextColor;
    NSAttributedString *shown = hint.length ? [[NSAttributedString alloc] initWithString:hint attributes:@{NSFontAttributeName: font, NSForegroundColorAttributeName: hint_ink, NSParagraphStyleAttributeName: p}] : nil;
    if (!same(t.placeholderAttributedString, shown)) t.placeholderAttributedString = shown;
    NSTextView *editor = (NSTextView *)t.currentEditor;
    if (editor && !editor.hasMarkedText) {
        if (!same(editor.font, font)) editor.font = font;
        if (!same(editor.textColor, ink)) editor.textColor = ink;
        editor.insertionPointColor = caret_color(v, ink);
    }
    put_text(v, bn_string(f->text));
    if (v->extras && !editor) t.attributedStringValue = styled(v, t, bn_field_text(v));
    dress_editor(v);
}

static void set_area(BNView *v, const BnField *f) {
    BNArea *t = area_of(v);
    if (!t) {
        /* It owns what it is made of. With the parts made here their text storage would own the view,
         * and somebody would have to let go of that. The layout manager is the one that measures. */
#ifndef GNUSTEP
        if (@available(macOS 12.0, *)) t = [BNArea textViewUsingTextLayoutManager:NO];
        t.frame = NSMakeRect(0, 0, 100, 10);
#endif
        if (!t) t = [[BNArea alloc] initWithFrame:NSMakeRect(0, 0, 100, 10)];
        t.textContainer.size = NSMakeSize(100, 1e7);
        t.textContainer.lineFragmentPadding = 0;
        t.textContainer.widthTracksTextView = YES;
        t.minSize = NSMakeSize(0, 0);
        t.maxSize = NSMakeSize(1e7, 1e7);
        t.verticallyResizable = YES;
        t.horizontallyResizable = NO;
        t.autoresizingMask = NSViewWidthSizable;
        t.drawsBackground = NO;
        t.richText = NO;
        t.importsGraphics = NO;
        t.allowsUndo = YES;
        t.focusRingType = NSFocusRingTypeNone;
        NSScrollView *s = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 100, 10)];
        s.drawsBackground = NO;
        s.contentView.drawsBackground = NO;
        s.borderType = NSNoBorder;
#ifndef GNUSTEP
        s.automaticallyAdjustsContentInsets = NO;
        s.scrollerStyle = NSScrollerStyleOverlay;
        s.hasVerticalScroller = YES;
        s.autohidesScrollers = YES;
#endif
        s.documentView = t;
        set_inner(v, s);
        v->edit = t;
        t.delegate = v;
    }
    NSColor *ink = f->style.color ? bn_ns_color(f->style.color) : NSColor.labelColor;
    NSFont *font = bn_font(f->style);
    double natural = bn_line_height(font), line = f->style.line_height > 0 ? f->style.line_height : natural;
    NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
    p.alignment = alignment(f->align);
    p.minimumLineHeight = p.maximumLineHeight = MIN(line, natural);
    p.lineSpacing = MAX(line - natural, 0);
    NSMutableDictionary *a = [@{NSFontAttributeName: font, NSForegroundColorAttributeName: ink, NSParagraphStyleAttributeName: p} mutableCopy];
    [a addEntriesFromDictionary:extras(f->style) ?: @{}];
    /* The space between lines comes after each: half of it goes before the first. */
    NSSize inset = NSMakeSize(0, MAX(line - natural, 0) / 2);
    if (!NSEqualSizes(inset, t.textContainerInset)) t.textContainerInset = inset;
    put_text(v, bn_string(f->text));
    NSTextStorage *all = t.textStorage;
    BOOL dressed = [a isEqualToDictionary:v->extras] && (!all.length || [[all attributesAtIndex:0 effectiveRange:NULL] isEqualToDictionary:a]);
    if (!dressed && !t.hasMarkedText) {
        if (all.length) [all setAttributes:a range:NSMakeRange(0, all.length)];
        t.defaultParagraphStyle = p;
        t.typingAttributes = a;
        v->extras = a;
    }
    v->prose = f->purpose == 0;
    NSString *hint = bn_string(f->hint);
    BnTextStyle h = f->style;
    h.color = f->hint_color ? f->hint_color : h.color;
    /* A text view has no hint, so the view around it draws one. */
    v->hint = hint.length ? [[BNText alloc] initWithString:hint style:h align:f->align] : nil;
}

void bn_set_field(BNView *v, BnIn *in) {
    BnField f = bn_field(in);
    NSRange at = bn_field_caret(v);
    BOOL edits = v->edit && bn_owner(bn_window.firstResponder) == v;
    v->max_len = f.max_len;
    v->read_only = f.read_only != 0;
    v->silent = YES;
    if (f.multiline) set_area(v, &f); else { v->hint = nil; set_line(v, &f); }
    if (edits && (bn_owner(bn_window.firstResponder) != v || !editor_of(v))) edit_again(v, at);
    v->silent = NO;
    bn_dress(v);
    bn_enable_inner(v, bn_enabled(v));
    bn_view_flush_access(v);
}

BOOL bn_type(BNView *v, NSString *s) {
    NSTextView *t = editor_of(v);
    if (t ? !t.isEditable : !field_of(v).isEditable) return NO;
    if (t) {
        [t insertText:s replacementRange:NSMakeRange(NSNotFound, 0)];
        return YES;
    }
    NSString *old = bn_field_text(v), *part = allowed(old, v->caret, s, v->max_len, YES) ?: s;
    NSRange at = within(v->caret, old);
    field_of(v).stringValue = [old stringByReplacingCharactersInRange:at withString:part];
    v->caret = NSMakeRange(at.location + part.length, 0);
    bn_edited(v);
    return YES;
}

/* The app does this in the user's place, so that it hears of the new text as it always does. */
static void as_the_user(BNView *v, void (^what)(void)) {
    BOOL was = bn_applying, silent = v->silent;
    bn_applying = v->silent = NO;
    what();
    bn_applying = was;
    v->silent = silent;
}

void bn_insert(BNView *v, NSString *s) {
    if (!v || !s.length || !bn_enabled(v)) return;
    if (bn_types(v)) { bn_end_composing(v); [(id<NSTextInputClient>)v insertText:s replacementRange:NSMakeRange(NSNotFound, 0)]; return; }
    if (!v->edit || v->read_only) return;
    as_the_user(v, ^{
        NSTextView *t = editor_of(v);
        if (t.hasMarkedText) { [t unmarkText]; bn_edited(v); }
#ifndef GNUSTEP
        [t breakUndoCoalescing];
#endif
        inserting = YES;
        bn_type(v, s);
        inserting = NO;
#ifndef GNUSTEP
        [t breakUndoCoalescing];
#endif
    });
}

void bn_end_composing(BNView *v) {
    if (!v) return;
    if (bn_types(v)) {
        if (!v->marked) return;
        [(id<NSTextInputClient>)v unmarkText];
#ifndef GNUSTEP
        [v.inputContext discardMarkedText]; /* its window goes */
#endif
        return;
    }
    NSTextView *t = v->edit ? editor_of(v) : nil;
    if (!t.hasMarkedText) return;
    as_the_user(v, ^{
        [t unmarkText];
#ifndef GNUSTEP
        [t.inputContext discardMarkedText]; /* its window goes */
#endif
        bn_edited(v);
    });
}

void bn_select(BNView *v, NSUInteger from, NSUInteger to) {
    if (!v || !v->edit) return;
    NSData *bytes = [bn_field_text(v) dataUsingEncoding:NSUTF8StringEncoding];
    NSUInteger a = MIN(MIN(from, to), bytes.length), b = MIN(MAX(from, to), bytes.length);
    /* Offsets are in bytes; one inside of a letter means the letter's start. */
    const uint8_t *p = bytes.bytes;
    while (a > 0 && a < bytes.length && (p[a] & 0xc0) == 0x80) a--;
    while (b > 0 && b < bytes.length && (p[b] & 0xc0) == 0x80) b--;
    NSUInteger from16 = [[NSString alloc] initWithBytes:p length:a encoding:NSUTF8StringEncoding].length;
    NSUInteger to16 = [[NSString alloc] initWithBytes:p length:b encoding:NSUTF8StringEncoding].length;
    NSRange r = NSMakeRange(from16, to16 - from16);
    NSTextView *t = editor_of(v);
    if (t) { t.selectedRange = r; return; }
    v->caret = r;
    v->chosen = YES;
}

/* AppKit selects everything in a field that gets the focus. That is right after Tab, but when the
 * app gives the focus, the user goes on typing at the end. */
void bn_edit_begins(BNView *v, BOOL tabbed) {
    NSString *s = bn_field_text(v);
    if (v->chosen) editor_of(v).selectedRange = within(v->caret, s);
    else if (v->typing.select_on_focus) editor_of(v).selectedRange = NSMakeRange(0, s.length);
    else if (!tabbed && field_of(v)) editor_of(v).selectedRange = NSMakeRange(s.length, 0);
    v->chosen = NO;
    dress_editor(v);
}

/* ---- the mouse in what is scaled or turned ---- */

/* Where the selection began that the pointer makes, and how much of the text it takes at a time. */
static NSRange bent_from;
static NSSelectionGranularity bent_by;

static NSRange bent_range(NSTextView *t, BNView *v, NSEvent *e) {
    NSRange at = NSMakeRange(MIN([t characterIndexForInsertionAtPoint:point_in(t, v, e)], t.string.length), 0);
    return bent_by == NSSelectByCharacter ? at : [t selectionRangeForProposedRange:at granularity:bent_by];
}

static NSButton *button_of(BNView *v) { return [v->inner isKindOfClass:[NSButton class]] ? (NSButton *)v->inner : nil; }

static BOOL is_over(BNView *v, NSEvent *e) { return NSPointInRect(point_in(v->inner, v, e), v->inner.bounds); }

void bn_bent_down(BNView *v, NSEvent *e) {
    if (!v->edit) {
        if ([v->inner isKindOfClass:[BNSlider class]]) [v->inner mouseDown:e];
        else [button_of(v) highlight:is_over(v, e)];
        return;
    }
    BOOL more = e.modifierFlags & NSEventModifierFlagShift && v->focused;
    if (!bn_focus(v)) return;
    NSTextView *t = editor_of(v);
    if (!t) return;
    bent_by = e.clickCount == 2 ? NSSelectByWord : e.clickCount > 2 ? NSSelectByParagraph : NSSelectByCharacter;
    bent_from = more ? t.selectedRange : bent_range(t, v, e);
    t.selectedRange = more ? NSUnionRange(bent_from, bent_range(t, v, e)) : bent_from;
}

void bn_bent_moved(BNView *v, NSEvent *e) {
    if (!v->edit) {
        if ([v->inner isKindOfClass:[BNSlider class]]) [v->inner mouseDragged:e];
        else [button_of(v) highlight:is_over(v, e)];
        return;
    }
    NSTextView *t = editor_of(v);
    if (!t) return;
    NSRange r = NSUnionRange(bent_from, bent_range(t, v, e));
    if (NSMaxRange(r) <= t.string.length) t.selectedRange = r;
}

void bn_bent_up(BNView *v, NSEvent *e) {
    [button_of(v) highlight:NO];
    if (e && v->edit) select_all_if_asked(v, e);
    if (e && !v->edit && v->control <= BN_SWITCH && is_over(v, e)) bn_press_control(v);
}

void bn_bent_menu(BNView *v, NSEvent *e) {
    if (!bn_focus(v)) return;
    NSTextView *t = editor_of(v);
    NSMenu *m = [t menuForEvent:e];
    if (m) [NSMenu popUpContextMenu:m withEvent:e forView:t];
}

/* ---- controls ---- */

@implementation BNView (Field)
- (void)pressed:(id)sender { (void)sender; bn_say(self, (BnEvent){.kind = BN_EV_PRESS, .a = 1}); }
- (void)toggled:(id)sender { bn_say(self, (BnEvent){.kind = BN_EV_TOGGLE, .a = (control == BN_SWITCH ? ((NSSwitch *)sender).state : ((NSButton *)sender).state) != 0}); }
- (void)slid:(id)sender { bn_say(self, (BnEvent){.kind = BN_EV_NUMBER, .a = [sender doubleValue]}); }
- (void)controlTextDidChange:(NSNotification *)note { (void)note; dress_editor(self); bn_edited(self); }
- (void)controlTextDidBeginEditing:(NSNotification *)note { (void)note; dress_editor(self); }
- (void)textDidChange:(NSNotification *)note { (void)note; bn_edited(self); }
- (void)textViewDidChangeSelection:(NSNotification *)note { (void)note; selection_changed(self); }
- (BOOL)textView:(NSTextView *)t shouldChangeTextInRange:(NSRange)r replacementString:(NSString *)s { return silent || may_change(t, r, s, max_len, NO); }

static BOOL is_break(SEL s) { return sel_isEqual(s, @selector(insertNewline:)) || sel_isEqual(s, @selector(insertNewlineIgnoringFieldEditor:)) || sel_isEqual(s, @selector(insertLineBreak:)); }

/* AppKit turns keys into commands for the text. Some of them mean nothing in a line of text and go
 * to the app, as they do when the field is a plain view. */
- (BOOL)control:(NSControl *)c textView:(NSTextView *)t doCommandBySelector:(SEL)s {
    (void)c, (void)t;
    if (is_break(s)) {
        bn_say(self, (BnEvent){.kind = BN_EV_SUBMIT});
        return YES;
    }
    SEL keys[] = {@selector(insertTab:), @selector(insertBacktab:), @selector(selectNextKeyView:), @selector(selectPreviousKeyView:), @selector(cancelOperation:), @selector(complete:), @selector(moveUp:), @selector(moveDown:),
                  @selector(pageUp:), @selector(pageDown:), @selector(scrollPageUp:), @selector(scrollPageDown:), @selector(noop:)};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        if (sel_isEqual(s, keys[i])) return bn_command_key();
    }
    return NO;
}
/* Tab moves the focus here as well. Option and Tab, which is another command, types one. Enter with
 * Command, Control or Option is the app's, as in a browser: it sends a comment. Where Enter alone sends, Shift or Option
 * with it breaks the line. */
- (BOOL)textView:(NSTextView *)t doCommandBySelector:(SEL)s {
    NSEvent *e = bn_event();
    if (is_break(s) && (typing.on_return == BN_DOES_SEND || typing.on_return == BN_DOES_SEND_AND_LEAVE)) {
        NSEventModifierFlags f = e.type == NSEventTypeKeyDown ? e.modifierFlags : 0;
        if (f & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) return bn_command_key();
        if (f & (NSEventModifierFlagShift | NSEventModifierFlagOption)) [t insertText:@"\n" replacementRange:NSMakeRange(NSNotFound, 0)];
        else bn_say(self, (BnEvent){.kind = BN_EV_SUBMIT});
        return YES;
    }
    if (is_break(s) && e.type == NSEventTypeKeyDown && e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption)) return bn_command_key();
    SEL keys[] = {@selector(insertTab:), @selector(insertBacktab:), @selector(selectNextKeyView:), @selector(selectPreviousKeyView:), @selector(cancelOperation:), @selector(complete:), @selector(noop:)};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        if (sel_isEqual(s, keys[i])) return bn_command_key();
    }
    return NO;
}
/* The caret stays where it was when the focus comes back. */
- (void)controlTextDidEndEditing:(NSNotification *)note {
    /* The next field gets the same editor, and what can be undone is about this one. */
    NSText *lent = note.userInfo[@"NSFieldEditor"];
    if ([lent isKindOfClass:[NSTextView class]] && ((NSTextView *)lent).textStorage) [lent.undoManager removeAllActionsWithTarget:((NSTextView *)lent).textStorage];
#ifdef GNUSTEP
    (void)note; /* the selection is gone by now */
#else
    NSText *t = note.userInfo[@"NSFieldEditor"];
    if (t) caret = NSMakeRange(NSMaxRange(t.selectedRange), 0);
#endif
}
@end

static NSView *make_control(uint8_t kind) {
    switch (kind) {
    case BN_CHECKBOX: {
        NSButton *b = [NSButton new];
        [b setButtonType:NSButtonTypeSwitch];
        return b;
    }
    case BN_SWITCH: return [NSSwitch new];
    case BN_SLIDER: {
        BNSlider *s = [[BNSlider alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)];
        s.continuous = YES;
        return s;
    }
    case BN_PROGRESS: {
        NSProgressIndicator *p = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(0, 0, 120, 20)];
        p.style = NSProgressIndicatorStyleBar;
        p.minValue = 0;
        p.maxValue = 1;
        return p;
    }
    case BN_SPINNER: {
        NSProgressIndicator *p = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(0, 0, 32, 32)];
        p.style = NSProgressIndicatorStyleSpinning;
        p.indeterminate = YES;
        [p startAnimation:nil];
        return p;
    }
    default: {
        NSButton *b = [NSButton new];
        [b setButtonType:NSButtonTypeMomentaryPushIn];
        b.bezelStyle = NSBezelStyleRounded;
        return b;
    }
    }
}

/* As large as AppKit wants it, without the shadow around it. */
static NSSize natural_size(NSView *v) {
    NSSize s = v.intrinsicContentSize, now = [v alignmentRectForFrame:v.frame].size;
    if (s.width <= 0 && [v isKindOfClass:[NSButton class]]) {
        [(NSButton *)v sizeToFit];
        s = [v alignmentRectForFrame:v.frame].size;
    }
    return NSMakeSize(s.width > 0 ? s.width : now.width, s.height > 0 ? s.height : now.height);
}

void bn_measure_control(BnControl c, double *w, double *h, double *baseline) {
    static NSView *samples[6];
    if (c.kind >= sizeof samples / sizeof *samples) return;
    if (!samples[c.kind]) samples[c.kind] = make_control(c.kind);
    NSView *s = samples[c.kind];
    if (c.kind == BN_BUTTON || c.kind == BN_CHECKBOX) ((NSButton *)s).title = bn_string(c.label);
    NSSize size = natural_size(s);
    /* These have no width of their own. */
    *w = ceil(c.kind == BN_SLIDER || c.kind == BN_PROGRESS ? MAX(size.width, 120) : size.width);
    *h = ceil(size.height);
    s.frame = [s frameForAlignmentRect:NSMakeRect(0, 0, *w, *h)];
    double base = c.kind == BN_BUTTON || c.kind == BN_CHECKBOX ? s.firstBaselineOffsetFromTop : 0;
    *baseline = base > 0 && base <= *h ? base : *h;
}

void bn_set_control(BNView *v, BnIn *in) {
    BnControl c = bn_control(in);
    if (!v->inner || v->control != c.kind) {
        set_inner(v, make_control(c.kind));
        v->control = c.kind;
        if ([v->inner isKindOfClass:[NSControl class]]) {
            NSControl *k = (NSControl *)v->inner;
            k.target = v;
            k.action = c.kind == BN_BUTTON ? @selector(pressed:) : c.kind == BN_SLIDER ? @selector(slid:) : @selector(toggled:);
        }
        bn_enable_inner(v, bn_enabled(v));
    }
    v->silent = YES;
    /* If the user moved on, the app answers that next. */
    BOOL ahead = bn_is_waiting(v, c.kind == BN_SLIDER ? BN_EV_NUMBER : BN_EV_TOGGLE);
    switch (c.kind) {
    case BN_BUTTON: ((NSButton *)v->inner).title = bn_string(c.label); break;
    case BN_CHECKBOX:
        ((NSButton *)v->inner).title = bn_string(c.label);
        if (!ahead) ((NSButton *)v->inner).state = c.value != 0 ? NSControlStateValueOn : NSControlStateValueOff;
        break;
    case BN_SWITCH: if (!ahead) ((NSSwitch *)v->inner).state = c.value != 0 ? NSControlStateValueOn : NSControlStateValueOff; break;
    case BN_SLIDER: {
        NSSlider *s = (NSSlider *)v->inner;
        s.minValue = c.lo;
        s.maxValue = MAX(c.hi, c.lo);
        if (!ahead && s.doubleValue != c.value) s.doubleValue = c.value;
        break;
    }
    case BN_PROGRESS: {
        NSProgressIndicator *p = (NSProgressIndicator *)v->inner;
        BOOL unknown = c.value < 0;
        if (!unknown && p.isIndeterminate) [p stopAnimation:nil];
        if (p.isIndeterminate != unknown) p.indeterminate = unknown;
        if (unknown) [p startAnimation:nil]; else p.doubleValue = MIN(c.value, 1);
        break;
    }
    default: break;
    }
    v->silent = NO;
    bn_view_flush_access(v);
}

/* The rest of the host sees `inner` in the content box of the node. */
void bn_place_inner(BNView *v) {
    NSRect in = bn_inside(v), f = in;
    if (field_of(v)) {
        /* The cell keeps two points free on either side, and centers nothing. */
#ifdef GNUSTEP
        double free = 0;
#else
        double free = 2;
#endif
        double h = natural_size(v->inner).height;
        f = NSMakeRect(in.origin.x - free, in.origin.y + (in.size.height - h) / 2, in.size.width + 2 * free, h);
        double s = bn_scale();
        f.origin.y = round(f.origin.y * s) / s;
    } else if (v->kind == BN_KIND_CONTROL) {
        /* One that needs more height than it gets stays centered. */
        double h = v->control == BN_SPINNER ? in.size.height : natural_size(v->inner).height;
        f = [v->inner frameForAlignmentRect:NSMakeRect(in.origin.x, in.origin.y + (in.size.height - h) / 2, in.size.width, h)];
    }
    if (!NSEqualRects(f, v->inner.frame)) v->inner.frame = f;
    /* By itself the text only follows the differences, and what is rounded off adds up. */
    BNArea *t = area_of(v);
    CGFloat wide = t ? ((NSScrollView *)v->inner).contentSize.width : 0;
    if (t && t.frame.size.width != wide) [t setFrameSize:NSMakeSize(wide, t.frame.size.height)];
}

void bn_enable_inner(BNView *v, BOOL on) {
    if ([v->inner isKindOfClass:[NSControl class]]) {
        NSControl *c = (NSControl *)v->inner;
        if (c.isEnabled != on) c.enabled = on;
    }
    BNArea *t = area_of(v);
    if (t) { t.editable = on && !v->read_only; t.selectable = on; }
}

BOOL bn_press_control(BNView *v) {
    if (!v->inner || v->control > BN_SWITCH || !bn_enabled(v) || !bn_reached(v)) return NO;
    [(NSControl *)v->inner performClick:nil];
    return YES;
}

void bn_set_number(BNView *v, double value) {
    NSSlider *s = (NSSlider *)v->inner;
    s.doubleValue = value;
    [v slid:s];
}
