// Ported from nsh crates/nsh-platform-ios/src/{input,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What typing is like in a field, or in a node whose text the app draws: the keyboard on the screen, what the system fills in and
 * corrects, colors, the entries of the menu for selected text, and what the app is told and asks for besides the text.
 * The text itself is in uikit_field.m. */
#import "uikit_host.h"

/* ---- the keyboard, and what the system does with what is typed ---- */

/* An app that says nothing of a field has said what it is for. */
static BnTyping typing_of(BNView *v) {
    enum { TEXT, PASSWORD, EMAIL, NUMBER, PHONE, URL, SEARCH };
    static const uint8_t boards[] = {BN_KEYS_TEXT, BN_KEYS_TEXT, BN_KEYS_EMAIL, BN_KEYS_SIGNED, BN_KEYS_PHONE, BN_KEYS_URL, BN_KEYS_SEARCH};
    static const uint8_t fills[] = {BN_FILL_AUTO, BN_FILL_PASSWORD, BN_FILL_EMAIL, BN_FILL_AUTO, BN_FILL_PHONE, BN_FILL_URL, BN_FILL_AUTO};
    BnTyping t = v->typing;
    uint8_t what = v->edit && v->purpose <= SEARCH ? v->purpose : TEXT;
    BOOL prose = what == TEXT || what == SEARCH;
    if (!v->typed) {
        t.keyboard = boards[what];
        t.autofill = fills[what];
        t.capitals = what == TEXT ? BN_CAPS_SENTENCES : BN_CAPS_NONE;
        t.correct = t.spelling = prose ? 0 : 1;
        t.label = what == SEARCH ? BN_RETURN_SEARCH : BN_RETURN_AUTO;
        t.secret = what == PASSWORD;
    }
    /* The host knows nothing of a text that the app draws, so it corrects nothing in it unless it is told to. */
    if (!v->edit) {
        if (t.correct == 0) t.correct = 1;
        if (t.spelling == 0) t.spelling = 1;
        if (t.capitals == BN_CAPS_AUTO) t.capitals = BN_CAPS_NONE;
    }
    return t;
}

static UITextContentType filled(uint8_t fill) {
    switch (fill) {
    case BN_FILL_OFF: return @""; /* nil would leave it to the system to guess */
    case BN_FILL_NAME: return UITextContentTypeName;
    case BN_FILL_GIVEN_NAME: return UITextContentTypeGivenName;
    case BN_FILL_FAMILY_NAME: return UITextContentTypeFamilyName;
    case BN_FILL_NICKNAME: return UITextContentTypeNickname;
    case BN_FILL_USERNAME: return UITextContentTypeUsername;
    case BN_FILL_PASSWORD: return UITextContentTypePassword;
    case BN_FILL_NEW_PASSWORD: return UITextContentTypeNewPassword;
    case BN_FILL_ONE_TIME_CODE: return UITextContentTypeOneTimeCode;
    case BN_FILL_EMAIL: return UITextContentTypeEmailAddress;
    case BN_FILL_PHONE: return UITextContentTypeTelephoneNumber;
    case BN_FILL_ORGANIZATION: return UITextContentTypeOrganizationName;
    case BN_FILL_JOB_TITLE: return UITextContentTypeJobTitle;
    case BN_FILL_STREET_ADDRESS: return UITextContentTypeFullStreetAddress;
    case BN_FILL_CITY: return UITextContentTypeAddressCity;
    case BN_FILL_REGION: return UITextContentTypeAddressState;
    case BN_FILL_POSTAL_CODE: return UITextContentTypePostalCode;
    case BN_FILL_COUNTRY: return UITextContentTypeCountryName;
    case BN_FILL_CARD_NAME: return UITextContentTypeCreditCardName;
    case BN_FILL_CARD_NUMBER: return UITextContentTypeCreditCardNumber;
    case BN_FILL_CARD_EXPIRY: return UITextContentTypeCreditCardExpiration;
    case BN_FILL_CARD_CODE: return UITextContentTypeCreditCardSecurityCode;
    case BN_FILL_BIRTHDAY: return UITextContentTypeBirthdate;
    case BN_FILL_URL: return UITextContentTypeURL;
    default: return nil;
    }
}

/* UIKit throws away what is in a field that turns secret, at the next letter. */
static void hide_letters(UITextField *f, BOOL secret) {
    if (f.secureTextEntry == secret) return;
    UITextRange *at = f.selectedTextRange;
    NSString *s = f.text;
    f.secureTextEntry = secret;
    if (!secret || !s.length || !f.isFirstResponder) return;
    f.text = @"";
    [f insertText:s];
    if (at) f.selectedTextRange = at;
}

/* UIKit lets only some of its classes have another view in place of the keyboard. */
@protocol BNTypes
- (void)setInputView:(UIView *)v;
@end

static BOOL same(NSString *a, NSString *b) { return a == b || [a isEqual:b]; }

/* One color stands for the caret, the handles and, lighter, for what is selected. */
static UIColor *tint_of(BNView *v, const BnTyping *t) {
    uint32_t caret = t->caret ? t->caret : v->caret_color, chosen = t->selection ? t->selection : v->selection_color;
    return caret ? bn_ns_color(caret) : chosen ? bn_ns_color(chosen | 0xff) : nil;
}

void bn_dress(BNView *v) {
    static const UIKeyboardType boards[] = {[BN_KEYS_AUTO] = UIKeyboardTypeDefault, [BN_KEYS_TEXT] = UIKeyboardTypeDefault, [BN_KEYS_EMAIL] = UIKeyboardTypeEmailAddress,
        [BN_KEYS_URL] = UIKeyboardTypeURL, [BN_KEYS_PHONE] = UIKeyboardTypePhonePad, [BN_KEYS_DIGITS] = UIKeyboardTypeNumberPad, [BN_KEYS_DECIMAL] = UIKeyboardTypeDecimalPad,
        /* The one for decimals has no minus sign. */
        [BN_KEYS_SIGNED] = UIKeyboardTypeNumbersAndPunctuation, [BN_KEYS_SEARCH] = UIKeyboardTypeDefault, [BN_KEYS_NONE] = UIKeyboardTypeDefault};
    static const UITextAutocapitalizationType capitals[] = {[BN_CAPS_AUTO] = UITextAutocapitalizationTypeSentences, [BN_CAPS_NONE] = UITextAutocapitalizationTypeNone,
        [BN_CAPS_SENTENCES] = UITextAutocapitalizationTypeSentences, [BN_CAPS_WORDS] = UITextAutocapitalizationTypeWords, [BN_CAPS_ALL] = UITextAutocapitalizationTypeAllCharacters};
    static const UIReturnKeyType labels[] = {[BN_RETURN_AUTO] = UIReturnKeyDefault, [BN_RETURN_RETURN] = UIReturnKeyDefault, [BN_RETURN_DONE] = UIReturnKeyDone, [BN_RETURN_GO] = UIReturnKeyGo,
        [BN_RETURN_NEXT] = UIReturnKeyNext, [BN_RETURN_SEARCH] = UIReturnKeySearch, [BN_RETURN_SEND] = UIReturnKeySend};
#define AT(list, i) list[(i) < sizeof list / sizeof *list ? (i) : 0]
    UIView<UITextInput> *t = (UIView<UITextInput> *)(v->edit ?: v->typer);
    if (!t) return;
    BnTyping k = typing_of(v);
    UITextField *line = [t isKindOfClass:[UITextField class]] ? (UITextField *)t : nil;
    BOOL masked = line && v->purpose == 1, none = k.keyboard == BN_KEYS_NONE || (line && v->read_only);
    /* A password that shows is still none that a keyboard should learn. */
    UIKeyboardType board = k.secret && !masked && AT(boards, k.keyboard) == UIKeyboardTypeDefault ? UIKeyboardTypeASCIICapable : AT(boards, k.keyboard);
    UIKeyboardAppearance look = k.look == 1 ? UIKeyboardAppearanceLight : k.look == 2 ? UIKeyboardAppearanceDark : UIKeyboardAppearanceDefault;
    UITextAutocapitalizationType caps = AT(capitals, k.capitals);
    UITextAutocorrectionType correct = k.correct == 1 ? UITextAutocorrectionTypeNo : k.correct == 2 ? UITextAutocorrectionTypeYes : UITextAutocorrectionTypeDefault;
    UITextSpellCheckingType spelling = k.spelling == 1 ? UITextSpellCheckingTypeNo : k.spelling == 2 ? UITextSpellCheckingTypeYes : UITextSpellCheckingTypeDefault;
    UIReturnKeyType enter = AT(labels, k.label);
    UITextContentType fill = filled(k.autofill);
    UIColor *tint = tint_of(v, &k);
    if (tint != t.tintColor && ![tint isEqual:t.tintColor]) t.tintColor = tint;
    if (line) hide_letters(line, masked);
    BOOL as_before = t.keyboardType == board && t.keyboardAppearance == look && t.autocapitalizationType == caps && t.autocorrectionType == correct && t.spellCheckingType == spelling
        && t.returnKeyType == enter && same(t.textContentType, fill) && (t.inputView != nil) == none;
    if (as_before && !v->dress_late) return;
    t.keyboardType = board;
    t.keyboardAppearance = look;
    t.autocapitalizationType = caps;
    t.autocorrectionType = correct;
    t.spellCheckingType = spelling;
    t.returnKeyType = enter;
    t.textContentType = fill;
    /* What is not corrected keeps its quotes and dashes as they were typed. */
    BOOL exact = k.correct == 1;
    t.smartQuotesType = exact ? UITextSmartQuotesTypeNo : UITextSmartQuotesTypeDefault;
    t.smartDashesType = exact ? UITextSmartDashesTypeNo : UITextSmartDashesTypeDefault;
    t.inlinePredictionType = exact || k.secret ? UITextInlinePredictionTypeNo : UITextInlinePredictionTypeDefault;
    /* What cannot be changed can still be selected and copied, for which no keyboard comes up. */
    [(id<BNTypes>)t setInputView:none ? [UIView new] : nil];
    /* A keyboard that is up already has to be asked for anew, which would end what is being composed. */
    v->dress_late = t.isFirstResponder && t.markedTextRange != nil;
    if (t.isFirstResponder && !v->dress_late) [t reloadInputViews];
}

void bn_set_typing(BNView *v, BnIn *in) {
    BnTyping t = bn_typing(in);
    if (in->bad) return;
    v->typing = t;
    v->typed = YES;
    if (!(t.tells & BN_TELLS_CARET)) v->told_caret = CGRectNull;
    bn_dress(v);
    bn_caret_moved(v);
}

BOOL bn_sends_by_return(BNView *v) { return v->typing.on_return == BN_DOES_SEND || v->typing.on_return == BN_DOES_SEND_AND_LEAVE; }

/* A tap puts the caret somewhere after this, so everything is selected later, unless the same gesture selected something, and
 * where the caret is is told then. */
void bn_select_if_asked(BNView *v) {
    v->told_caret = CGRectNull;
    if (!v->typing.select_on_focus && !(v->typing.tells & BN_TELLS_CARET)) return;
    __weak BNView *me = v;
    dispatch_async(dispatch_get_main_queue(), ^{
        BNView *v = me;
        if (!v) return;
        UIView<UITextInput> *t = (UIView<UITextInput> *)v->edit;
        if (!t.isFirstResponder) return;
        if (v->typing.select_on_focus && t.selectedTextRange.isEmpty) t.selectedTextRange = [t textRangeFromPosition:t.beginningOfDocument toPosition:t.endOfDocument];
        bn_caret_moved(v);
    });
}

/* ---- what the app is told ---- */

void bn_say_typing(BNView *v, NSString *what) {
    if (v->typing.tells & BN_TELLS_TYPING && what.length) bn_say(v, (BnEvent){.kind = BN_EV_TYPING, .text = what.UTF8String});
}

void bn_say_composing(BNView *v, NSString *s) {
    if (!(v->typing.tells & BN_TELLS_COMPOSING) || (s.length ? [s isEqual:v->told_composing] : !v->told_composing)) return;
    v->told_composing = s.length ? [s copy] : nil;
    bn_say(v, (BnEvent){.kind = BN_EV_COMPOSING, .text = s.UTF8String});
}

void bn_end_composing(BNView *v) {
    UIView<UITextInput> *t = (UIView<UITextInput> *)(v->edit ?: v->typer);
    if (t.markedTextRange) [t unmarkText];
}

/* ---- the menu for selected text ---- */

void bn_set_menu(BNView *v, BnIn *in) {
    NSMutableArray *all = [NSMutableArray array];
    for (uint16_t n = bn_u16(in); n > 0 && !in->bad; n--) {
        BnAction a = bn_action(in);
        if (!in->bad) [all addObject:@[bn_string(a.name), bn_string(a.label)]];
    }
    if (!in->bad) v->menu = all.count ? all : nil;
}

/* The app's own come first: on a phone the menu shows three or four at once. */
UIMenu *bn_menu_with_own(BNView *v, NSArray<UIMenuElement *> *s, NSString *selected) {
    NSMutableArray<UIMenuElement *> *all = [NSMutableArray array];
    __weak BNView *me = v;
    for (NSArray<NSString *> *i in v->menu) {
        NSString *name = i[0];
        [all addObject:[UIAction actionWithTitle:i[1] image:nil identifier:nil handler:^(UIAction *a) {
            (void)a;
            bn_say(me, (BnEvent){.kind = BN_EV_MENU_ITEM, .text = [NSString stringWithFormat:@"%@\x1f%@", name, selected].UTF8String});
        }]];
    }
    /* With nothing selected there is nothing to do it with, but in an editor of the app's own only that knows. */
    if (!selected.length && v->edit) [all removeAllObjects];
    [all addObjectsFromArray:s];
    return [UIMenu menuWithChildren:all];
}

/* ---- what the app has a field do ---- */

void bn_edit(uint8_t what, BNView *v) {
    static NSString *const names[] = {[BN_EDIT_CUT] = @"cut:", [BN_EDIT_COPY] = @"copy:", [BN_EDIT_PASTE] = @"paste:", [BN_EDIT_SELECT_ALL] = @"selectAll:"};
    UIResponder *r = v ? v->edit : bn_picked() ? bn_stage : nil;
    if (!r) return;
    if (what == BN_EDIT_UNDO || what == BN_EDIT_REDO) {
        NSUndoManager *u = v ? r.undoManager : nil;
        if (what == BN_EDIT_UNDO && u.canUndo) [u undo];
        if (what == BN_EDIT_REDO && u.canRedo) [u redo];
        return;
    }
    SEL act = what < sizeof names / sizeof *names && names[what] ? NSSelectorFromString(names[what]) : NULL;
    if (act && [r canPerformAction:act withSender:nil]) [UIApplication.sharedApplication sendAction:act to:r from:nil forEvent:nil];
}

/* ---- pasting ---- */

/* Asking what is there shows the user nothing, and reading it does. */
BOOL bn_can_paste(BNView *v) {
    UIPasteboard *b = UIPasteboard.generalPasteboard;
    return v->typing.tells & (BN_TELLS_PASTE | BN_HOLDS_PASTE) && !v->read_only && bn_enabled(v) && b.numberOfItems > 0;
}

BOOL bn_paste(BNView *v) {
    if (!bn_can_paste(v)) return NO;
    UIPasteboard *b = UIPasteboard.generalPasteboard;
    NSString *all = bn_goods_on(b, v->typing.paste_most);
    if (all) bn_say(v, (BnEvent){.kind = BN_EV_PASTED, .text = all.UTF8String});
    if (v->typing.tells & BN_HOLDS_PASTE) return YES;
    /* The app types it into a text that it draws. */
    if (!v->edit) return NO;
    /* Not UIKit's own way: what is refused of that leaves a step to undo that ends the app. */
    NSString *s = b.string;
    if (s.length) bn_type(v, s);
    return YES;
}
