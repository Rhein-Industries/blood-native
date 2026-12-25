// Ported from nsh crates/nsh-platform-ios/src/{input,text_input}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* UIKit's own text fields and text views, without borders of their own: the node draws those. What
 * the app changes here never comes back as an event, for which `silent` is there. uikit_typing.m has the keyboard, the
 * menus and pasting. */
#import "uikit_host.h"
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

/* ---- the views ---- */

/* Keys that mean nothing to a text go to the app. */
#define HEARS_KEYS \
    - (void)pressesBegan:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e { if (!bn_presses(p, YES, self)) [super pressesBegan:p withEvent:e]; } \
    - (void)pressesEnded:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e { if (!bn_presses(p, NO, self)) [super pressesEnded:p withEvent:e]; } \
    - (void)pressesCancelled:(NSSet<UIPress *> *)p withEvent:(UIPressesEvent *)e { bn_let_keys_go(); [super pressesCancelled:p withEvent:e]; }

static BOOL measures; /* somebody asks where the caret is, also if it does not show */

/* What both kinds of fields do in ways of their own. A key that deletes does nothing in an empty one, which nobody else would
 * tell the app. */
#define TYPES_FOR_THE_APP \
    - (CGRect)caretRectForPosition:(UITextPosition *)p { BNView *v = bn_owner(self); return v && v->typing.hide_caret && !measures ? CGRectZero : [super caretRectForPosition:p]; } \
    - (void)deleteBackward { BNView *v = bn_owner(self); if (v && !v->silent && !self.hasText) bn_say_typing(v, @"Backspace"); [super deleteBackward]; } \
    - (BOOL)canPerformAction:(SEL)a withSender:(id)sender { BNView *v = bn_owner(self); return (a == @selector(paste:) && v && bn_can_paste(v)) || [super canPerformAction:a withSender:sender]; } \
    - (void)paste:(id)sender { \
        BNView *v = bn_owner(self); \
        if (v && bn_paste(v)) return; \
        if (v) v->inserting = YES; \
        [super paste:sender]; \
        if (v) v->inserting = NO; \
    }

@interface BNField : UITextField
@end
@implementation BNField
BN_TELLS_FOCUS
HEARS_KEYS
TYPES_FOR_THE_APP
@end

@interface BNArea : UITextView {
@public
    BOOL breaks; /* the line, whatever return does otherwise */
}
@end
@implementation BNArea
BN_TELLS_FOCUS
HEARS_KEYS
TYPES_FOR_THE_APP
/* Where return sends, Shift or Option with it on a keyboard that is attached still breaks the line. */
- (NSArray<UIKeyCommand *> *)keyCommands {
    static NSArray<UIKeyCommand *> *all;
    BNView *v = bn_owner(self);
    if (!v || !bn_sends_by_return(v)) return [super keyCommands];
    if (!all) {
        UIKeyCommand *shift = [UIKeyCommand keyCommandWithInput:@"\r" modifierFlags:UIKeyModifierShift action:@selector(breakLine:)];
        UIKeyCommand *option = [UIKeyCommand keyCommandWithInput:@"\r" modifierFlags:UIKeyModifierAlternate action:@selector(breakLine:)];
        shift.wantsPriorityOverSystemBehavior = option.wantsPriorityOverSystemBehavior = YES;
        all = @[shift, option];
    }
    return all;
}
- (void)breakLine:(id)sender {
    (void)sender;
    breaks = YES;
    [self insertText:@"\n"];
    breaks = NO;
}
@end

void bn_set_inner(BNView *v, UIView *inner) {
    BOOL was = v->silent;
    v->silent = YES;
    if (v->edit.isFirstResponder) [v->edit resignFirstResponder];
    [v->inner removeFromSuperview];
    v->silent = was;
    v->inner = inner;
    v->edit = nil;
    if (inner) [v insertSubview:inner atIndex:0];
}

static BNField *field_of(BNView *v) { return [v->edit isKindOfClass:[BNField class]] ? (BNField *)v->edit : nil; }
static BNArea *area_of(BNView *v) { return [v->edit isKindOfClass:[BNArea class]] ? (BNArea *)v->edit : nil; }
static UIView<UITextInput> *editor_of(BNView *v) { return (UIView<UITextInput> *)v->edit; }

/* ---- what is in them ---- */

static NSString *raw_text(BNView *v) { return (field_of(v) ? field_of(v).text : area_of(v).text) ?: @""; }

/* UIKit counts in the same units as NSString. */
static NSRange range_of(UIView<UITextInput> *t, UITextRange *r) {
    if (!r) return NSMakeRange(NSNotFound, 0);
    NSInteger a = [t offsetFromPosition:t.beginningOfDocument toPosition:r.start], b = [t offsetFromPosition:t.beginningOfDocument toPosition:r.end];
    return a < 0 || b < a ? NSMakeRange(NSNotFound, 0) : NSMakeRange((NSUInteger)a, (NSUInteger)(b - a));
}

static void choose(UIView<UITextInput> *t, NSRange r) {
    UITextPosition *a = [t positionFromPosition:t.beginningOfDocument offset:(NSInteger)r.location];
    UITextPosition *b = a ? [t positionFromPosition:a offset:(NSInteger)r.length] : nil;
    if (b) t.selectedTextRange = [t textRangeFromPosition:a toPosition:b];
}

static BOOL composing(BNView *v) { return editor_of(v).markedTextRange != nil; }
BOOL bn_composes(BNView *v) { return v->edit && composing(v); }

/* What an input method has so far. */
static NSString *composed(BNView *v) {
    UITextRange *m = editor_of(v).markedTextRange;
    return m ? [editor_of(v) textInRange:m] ?: @"" : @"";
}

/* What an input method shows while it is at work does not belong to the text yet. */
static NSString *text_of(BNView *v) {
    NSString *s = raw_text(v);
    NSRange m = range_of(editor_of(v), editor_of(v).markedTextRange);
    return m.location != NSNotFound && NSMaxRange(m) <= s.length ? [s stringByReplacingCharactersInRange:m withString:@""] : s;
}

BOOL bn_shows_hint(BNView *v) { return v->hint && !raw_text(v).length; }

/* A field that is not being edited has no caret of its own. */
static NSRange caret_of(BNView *v) {
    NSRange r = v->edit.isFirstResponder ? range_of(editor_of(v), editor_of(v).selectedTextRange) : NSMakeRange(NSNotFound, 0);
    return r.location == NSNotFound ? v->caret : r;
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

/* ---- telling the app ---- */

/* Offsets are in bytes. */
static void say_selection(BNView *v) {
    if (!(v->wants & BN_WANTS_SELECT)) return;
    NSString *s = text_of(v);
    NSRange r = within(caret_of(v), s);
    NSUInteger from = [[s substringToIndex:r.location] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    bn_say(v, (BnEvent){.kind = BN_EV_SELECT, .a = (double)from, .b = (double)(from + [[s substringWithRange:r] lengthOfBytesUsingEncoding:NSUTF8StringEncoding])});
}

static void selection_changed(BNView *v) {
    if (v->silent || (bn_applying && !bn_as_user) || !v->edit || composing(v)) return;
    if (v->edit.isFirstResponder) v->caret = caret_of(v);
    /* In the middle of a change: `edited` tells of both. */
    if (![text_of(v) isEqual:v->known]) return;
    say_selection(v);
    bn_caret_moved(v);
}

NSString *bn_selected_text(BNView *v) {
    UITextRange *r = v->edit ? editor_of(v).selectedTextRange : nil;
    return r ? [editor_of(v) textInRange:r] ?: @"" : @"";
}

void bn_caret_moved(BNView *v) {
    UITextRange *r = v->typing.tells & BN_TELLS_CARET && v->edit.isFirstResponder ? editor_of(v).selectedTextRange : nil;
    if (!r) return;
    measures = YES;
    CGRect at = [v convertRect:[editor_of(v) caretRectForPosition:r.end] fromView:v->edit];
    measures = NO;
    BOOL known = !CGRectIsNull(at) && isfinite(at.origin.x) && isfinite(at.origin.y) && isfinite(at.size.width) && isfinite(at.size.height);
    if (!known || CGRectEqualToRect(at, v->told_caret)) return;
    v->told_caret = at;
    bn_say(v, (BnEvent){.kind = BN_EV_CARET, .a = at.origin.x, .b = at.origin.y, .c = at.size.width, .d = at.size.height});
}

/* What an input method ends with is not cut while it is at work. */
static void keep_length(BNView *v) {
    NSString *s = raw_text(v);
    NSUInteger most = MAX(v->max_len, count_letters(v->known)), all = count_letters(s);
    if (!v->max_len || all <= most) return;
    NSUInteger to = place_in(NSMaxRange(caret_of(v)), s), from = to;
    while (from > 0 && all - count_letters([s substringWithRange:NSMakeRange(from, to - from)]) > most) from = [s rangeOfComposedCharacterSequenceAtIndex:from - 1].location;
    v->silent = YES;
    choose(editor_of(v), NSMakeRange(from, to - from));
    [editor_of(v) replaceRange:editor_of(v).selectedTextRange withText:@""];
    v->silent = NO;
}

static void edited(BNView *v) {
    if (!v->edit || v->silent) return;
    if (v->hint) { bn_view_change(v, YES); bn_view_flush(); }
    if (composing(v)) { bn_say_composing(v, composed(v)); bn_caret_moved(v); return; }
    if (v->dress_late) bn_dress(v);
    keep_length(v);
    v->caret = caret_of(v);
    NSString *s = text_of(v);
    if ([s isEqual:v->known]) {
        bn_say_composing(v, @"");
        /* What was composed is given up, and the app's text can go in now. */
        if (v->held) dispatch_async(dispatch_get_main_queue(), ^{ bn_run(); });
        return;
    }
    v->known = s;
    /* What the app wanted before it hears of this is out of date. */
    v->held = nil;
    bn_say(v, (BnEvent){.kind = BN_EV_TEXT, .text = s.UTF8String});
    say_selection(v);
    bn_say_composing(v, @"");
    bn_caret_moved(v);
}

/* Returns whether UIKit may make the change itself. */
static BOOL may_change(BNView *v, NSRange range, NSString *s) {
    if (v->silent) return YES;
    if (v->read_only) return NO;
    /* An input method is still at work: what it ends with is looked at then. */
    if (composing(v)) return YES;
    BOOL enter = [s isEqual:@"\n"];
    if (!v->inserting) {
        if (s.length || range.length) bn_say_typing(v, enter ? @"Enter" : s.length ? s : @"Backspace");
        if (enter && area_of(v) && !area_of(v)->breaks && bn_sends_by_return(v)) { bn_say(v, (BnEvent){.kind = BN_EV_SUBMIT}); return NO; }
    }
    NSString *old = raw_text(v);
    if (NSMaxRange(range) > old.length) return YES;
    NSString *part = allowed(old, range, s, v->max_len, v->one_line);
    if (!part) return YES;
    if (part.length) {
        v->silent = YES;
        choose(editor_of(v), range);
        [editor_of(v) replaceRange:editor_of(v).selectedTextRange withText:part];
        v->silent = NO;
        edited(v);
    }
    return NO;
}

@implementation BNView (Field)
- (BOOL)textField:(UITextField *)t shouldChangeCharactersInRange:(NSRange)r replacementString:(NSString *)s { (void)t; return may_change(self, r, s); }
- (void)textFieldDidChangeSelection:(UITextField *)t { (void)t; selection_changed(self); }
- (void)textChanged:(id)sender { (void)sender; edited(self); }
/* Whether the keyboard goes away then is for the app to say. */
- (BOOL)textFieldShouldReturn:(UITextField *)t { (void)t; bn_say_typing(self, @"Enter"); bn_say(self, (BnEvent){.kind = BN_EV_SUBMIT}); return NO; }
- (void)textFieldDidBeginEditing:(UITextField *)t { (void)t; bn_select_if_asked(self); }
- (UIMenu *)textField:(UITextField *)t editMenuForCharactersInRange:(NSRange)r suggestedActions:(NSArray<UIMenuElement *> *)s { (void)t, (void)r; return bn_menu_with_own(self, s, bn_selected_text(self)); }
- (BOOL)textView:(UITextView *)t shouldChangeTextInRange:(NSRange)r replacementText:(NSString *)s { (void)t; return may_change(self, r, s); }
- (void)textViewDidChange:(UITextView *)t { (void)t; edited(self); }
- (void)textViewDidChangeSelection:(UITextView *)t { (void)t; selection_changed(self); }
- (void)textViewDidBeginEditing:(UITextView *)t { (void)t; bn_select_if_asked(self); }
- (UIMenu *)textView:(UITextView *)t editMenuForTextInRange:(NSRange)r suggestedActions:(NSArray<UIMenuElement *> *)s { (void)t, (void)r; return bn_menu_with_own(self, s, bn_selected_text(self)); }
/* Of a text of several lines that has more than it shows. */
- (void)scrollViewDidScroll:(UIScrollView *)s { (void)s; if (edit && !silent) bn_caret_moved(self); }
@end

/* ---- what the app wants ---- */

static NSHashTable<BNView *> *waiting; /* fields with a text in `held` */
static BOOL again;                      /* the app has said nothing new about the field */

static void write(BNView *v, NSString *s) {
    if (field_of(v)) { field_of(v).text = s; return; }
    BNArea *t = area_of(v);
    t.attributedText = [[NSAttributedString alloc] initWithString:s attributes:v->extras];
    /* An empty text has nothing that these could be read from. */
    t.typingAttributes = v->extras;
}

/* The app's text, unless the user is ahead of it: then the app answers that next. While an input
 * method is at work, a new text would end that. */
static void put_text(BNView *v, NSString *s) {
    if (again || bn_is_waiting(v, BN_EV_TEXT)) s = v->held ?: v->known;
    v->held = nil;
    if (composing(v)) {
        if (!waiting) waiting = [NSHashTable weakObjectsHashTable];
        [waiting addObject:v];
        v->held = s;
        return;
    }
    v->known = s;
    if ([raw_text(v) isEqualToString:s]) return;
    NSRange at = within(NSMakeRange(NSMaxRange(caret_of(v)), 0), s);
    write(v, s);
    v->caret = at;
    if (!v->edit.isFirstResponder) return;
    choose(editor_of(v), at);
    /* What can be undone is about the text before. */
    [v->edit.undoManager removeAllActions];
}

void bn_edits_settle(void) {
    for (BNView *v in waiting.allObjects) {
        if (v->edit && composing(v)) continue;
        [waiting removeObject:v];
        if (!v->held || !v->edit) continue;
        v->silent = YES;
        put_text(v, v->held);
        v->silent = NO;
        if (v->hint) bn_view_change(v, YES);
    }
}

/* The sides are those of the language, as in the texts around the field, and not those of what is typed. */
static NSTextAlignment alignment(uint8_t a) {
    if (a == BN_ALIGN_CENTER || a == BN_ALIGN_JUSTIFY) return a == BN_ALIGN_CENTER ? NSTextAlignmentCenter : NSTextAlignmentJustified;
    return (a == BN_ALIGN_END) != bn_is_rtl() ? NSTextAlignmentRight : NSTextAlignmentLeft;
}

static NSMutableDictionary *attributes(const BnField *f) {
    NSMutableDictionary *a = [@{NSFontAttributeName: bn_font(f->style), NSForegroundColorAttributeName: f->style.color ? bn_ns_color(f->style.color) : UIColor.labelColor} mutableCopy];
    if (f->style.spacing != 0) a[NSKernAttributeName] = @(f->style.spacing);
    if (f->style.decoration & 1) a[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
    if (f->style.decoration & 2) a[NSStrikethroughStyleAttributeName] = @(NSUnderlineStyleSingle);
    return a;
}

static void set_line(BNView *v, const BnField *f) {
    BNField *t = field_of(v);
    if (!t) {
        t = [[BNField alloc] initWithFrame:CGRectMake(0, 0, 100, 30)];
        t.borderStyle = UITextBorderStyleNone;
        t.delegate = v;
        [t addTarget:v action:@selector(textChanged:) forControlEvents:UIControlEventEditingChanged];
        bn_set_inner(v, t);
        v->edit = t;
        v->extras = nil;
    }
    bn_dress(v);
    NSMutableDictionary *a = attributes(f);
    NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
    p.alignment = alignment(f->align);
    p.lineBreakMode = NSLineBreakByClipping;
    a[NSParagraphStyleAttributeName] = p;
    /* Setting these ends what is being composed. */
    if (![a isEqual:v->extras] && !composing(v)) { t.defaultTextAttributes = a; v->extras = a; }
    NSString *hint = bn_string(f->hint);
    NSMutableDictionary *h = [a mutableCopy];
    h[NSForegroundColorAttributeName] = f->hint_color ? bn_ns_color(f->hint_color) : UIColor.placeholderTextColor;
    NSAttributedString *shown = hint.length ? [[NSAttributedString alloc] initWithString:hint attributes:h] : nil;
    if (shown != t.attributedPlaceholder && ![shown isEqual:t.attributedPlaceholder]) t.attributedPlaceholder = shown;
    put_text(v, bn_string(f->text));
}

static void set_area(BNView *v, const BnField *f) {
    BNArea *t = area_of(v);
    if (!t) {
        /* The layout manager is the one that measures. */
        t = [BNArea textViewUsingTextLayoutManager:NO];
        t.textContainer.lineFragmentPadding = 0;
        t.backgroundColor = UIColor.clearColor;
        t.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        t.delegate = v;
        bn_set_inner(v, t);
        v->edit = t;
        v->extras = nil;
    }
    bn_dress(v);
    NSMutableDictionary *a = attributes(f);
    double natural = bn_line_height(a[NSFontAttributeName]), line = f->style.line_height > 0 ? f->style.line_height : natural;
    NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
    p.alignment = alignment(f->align);
    p.minimumLineHeight = p.maximumLineHeight = MIN(line, natural);
    p.lineSpacing = MAX(line - natural, 0);
    a[NSParagraphStyleAttributeName] = p;
    /* The space between lines comes after each: half of it goes before the first. */
    UIEdgeInsets inset = UIEdgeInsetsMake(MAX(line - natural, 0) / 2, 0, 0, 0);
    if (!UIEdgeInsetsEqualToEdgeInsets(inset, t.textContainerInset)) t.textContainerInset = inset;
    BOOL dress = ![a isEqual:v->extras] && !composing(v);
    if (dress) v->extras = a;
    put_text(v, bn_string(f->text));
    if (dress) {
        [t.textStorage setAttributes:a range:NSMakeRange(0, t.textStorage.length)];
        t.typingAttributes = a;
    }
    NSString *hint = bn_string(f->hint);
    BnTextStyle h = f->style;
    h.color = f->hint_color ? f->hint_color : h.color;
    /* A text view has no hint, so the view around it draws one. */
    v->hint = hint.length ? [[BNText alloc] initWithString:hint style:h align:f->align] : nil;
}

void bn_set_field(BNView *v, BnIn *in) {
    BnField f = bn_field(in);
    if (in->bad) return;
    BOOL edits = v->edit.isFirstResponder, other = f.multiline ? !area_of(v) : !field_of(v);
    NSRange at = caret_of(v);
    v->max_len = f.max_len;
    v->read_only = f.read_only != 0;
    v->one_line = !f.multiline;
    v->purpose = f.purpose;
    v->caret_color = f.letters.caret;
    v->selection_color = f.letters.selection;
    v->silent = YES;
    if (f.multiline) set_area(v, &f); else { v->hint = nil; set_line(v, &f); }
    if (edits && other) {
        [v->edit becomeFirstResponder];
        choose(editor_of(v), within(at, raw_text(v)));
    }
    v->silent = NO;
    bn_enable_inner(v, bn_enabled(v));
    bn_speak(v);
}

void bn_dress_again(BNView *v) {
    again = v->known != nil;
    bn_view_set_content(v, v->content);
    again = NO;
}

void bn_select(BNView *v, NSUInteger from, NSUInteger to) {
    if (!v || !v->edit) return;
    NSData *bytes = [text_of(v) dataUsingEncoding:NSUTF8StringEncoding];
    NSUInteger a = MIN(MIN(from, to), bytes.length), b = MIN(MAX(from, to), bytes.length);
    /* Offsets are in bytes; one inside of a letter means the letter's start. */
    const uint8_t *p = bytes.length ? bytes.bytes : (const uint8_t *)"";
    while (a > 0 && a < bytes.length && (p[a] & 0xc0) == 0x80) a--;
    while (b > 0 && b < bytes.length && (p[b] & 0xc0) == 0x80) b--;
    NSUInteger from16 = [[NSString alloc] initWithBytes:p length:a encoding:NSUTF8StringEncoding].length;
    NSUInteger to16 = [[NSString alloc] initWithBytes:p length:b encoding:NSUTF8StringEncoding].length;
    v->caret = NSMakeRange(from16, to16 - from16);
    if (v->edit.isFirstResponder) choose(editor_of(v), v->caret); else v->chosen = YES;
}

/* Passes by the delegate, so the limits are looked at here. */
void bn_type(BNView *v, NSString *s) {
    if (!v->edit || v->read_only) return;
    if (composing(v)) bn_end_composing(v);
    NSString *old = raw_text(v);
    NSRange at = within(caret_of(v), old);
    s = allowed(old, at, s, v->max_len, v->one_line) ?: s;
    if (!s.length) return;
    BOOL was = v->inserting;
    v->inserting = YES;
    if (v->edit.isFirstResponder) [editor_of(v) insertText:s];
    else {
        v->silent = YES;
        write(v, [old stringByReplacingCharactersInRange:at withString:s]);
        v->silent = NO;
        v->caret = NSMakeRange(at.location + s.length, 0);
    }
    v->inserting = was;
    edited(v);
}

/* After Tab everything is selected. When the app gives the focus, the user goes on typing where the
 * caret was, or at the end. */
void bn_edit_begins(BNView *v, BOOL tabbed) {
    NSString *s = raw_text(v);
    NSRange r = v->chosen ? within(v->caret, s) : (tabbed && v->one_line) || v->typing.select_on_focus ? NSMakeRange(0, s.length) : NSMakeRange(s.length, 0);
    v->chosen = NO;
    choose(editor_of(v), r);
}

CGRect bn_caret_on_stage(BNView *v) {
    CGRect r = CGRectNull;
    UIView *in = v;
    if (v->edit) {
        UITextRange *at = editor_of(v).selectedTextRange;
        measures = YES;
        if (at) r = [editor_of(v) caretRectForPosition:at.end];
        measures = NO;
        in = v->edit;
    } else if (!CGRectIsEmpty(v->type_at)) {
        r = v->type_at;
    }
    BOOL known = !CGRectIsNull(r) && isfinite(r.origin.x) && isfinite(r.origin.y) && isfinite(r.size.width) && isfinite(r.size.height);
    return known ? [bn_stage convertRect:r fromView:in] : bn_on_stage(v);
}

/* ---- their place ---- */

void bn_place_inner(BNView *v) {
    if (!v->edit) { bn_place_control(v); return; }
    CGRect in = bn_inside(v);
    if (CGRectEqualToRect(in, v->inner.frame)) return;
    v->inner.frame = in;
    bn_caret_moved(v);
}

void bn_enable_inner(BNView *v, BOOL on) {
    if ([v->inner isKindOfClass:[UIControl class]]) {
        UIControl *c = (UIControl *)v->inner;
        if (c.isEnabled != on) c.enabled = on;
    }
    BNArea *t = area_of(v);
    if (t) { t.editable = on && !v->read_only; t.selectable = on; }
}
