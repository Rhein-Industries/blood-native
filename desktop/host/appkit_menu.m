// Ported from nsh crates/nsh-platform-macos/src/{text,edit_menu}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The menu that a text has on the right button: for one that can be selected what AppKit's own text views offer for text that
 * nobody can change, for an editor that the app draws what one can do to its text. The app's own items come
 * last. Words come from AppKit where it has them, in the user's language. */
#import "appkit_host.h"

static NSString *word(NSString *key) {
    NSBundle *appkit = [NSBundle bundleWithIdentifier:@"com.apple.AppKit"];
    return [appkit localizedStringForKey:key value:key table:@"MenuCommands"] ?: key;
}

static NSString *selection_of(BNView *v) {
    if (v->text) return NSMaxRange(v->selected) <= v->text.shown.length ? [v->text.shown substringWithRange:v->selected] : @"";
    return v->told_text && NSMaxRange(v->told_selected) <= v->told_text.length ? [v->told_text substringWithRange:v->told_selected] : @"";
}

static NSString *trimmed(NSString *s) { return [s stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]; }

enum { LOOKED_UP = 30 }; /* letters of the selection that the menu shows */

static NSString *look_up_title(NSString *s) {
    s = trimmed(s);
    BOOL long_one = s.length > LOOKED_UP;
    if (long_one) s = [s substringToIndex:[s rangeOfComposedCharacterSequenceAtIndex:LOOKED_UP].location];
    /* AppKit's keys spell the signs out. */
    NSString *key = long_one ? @"Look Up \\U201C%@\\U2026\\U201D" : @"Look Up \\U201C%@\\U201D", *in = word(key);
    if ([in isEqual:key] || [in rangeOfString:@"%@"].location == NSNotFound) in = long_one ? @"Look Up \u201c%@\u2026\u201d" : @"Look Up \u201c%@\u201d";
    return [in stringByReplacingOccurrencesOfString:@"%@" withString:s];
}

/* AppKit names these only in the menu of its own text views. */
static NSString *speech_word(SEL action, NSString *english) {
    for (NSMenuItem *i in NSTextView.defaultMenu.itemArray) {
        for (NSMenuItem *k in i.submenu.itemArray) {
            if (!k.action || !sel_isEqual(k.action, @selector(startSpeaking:))) continue;
            if (!action) return i.title;
            for (NSMenuItem *o in i.submenu.itemArray) if (o.action && sel_isEqual(o.action, action)) return o.title;
        }
    }
    return english;
}

static NSMenuItem *add(NSMenu *m, NSString *title, SEL action, BNView *v, BOOL on) {
    NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:@""];
    i.target = v;
    i.enabled = on;
    [m addItem:i];
    return i;
}

static void part(NSMenu *m) { if (m.numberOfItems && ![m itemAtIndex:m.numberOfItems - 1].isSeparatorItem) [m addItem:NSMenuItem.separatorItem]; }

void bn_add_own_items(NSMenu *m, BNView *v) {
    if (!v->menu.count) return;
    part(m);
    for (NSArray<NSString *> *own in v->menu) add(m, own[1], @selector(bnOwnItem:), v, YES).representedObject = own[0];
}

static NSSpeechSynthesizer *speaker;

NSMenu *bn_text_menu(BNView *v) {
    NSMenu *m = [[NSMenu alloc] initWithTitle:@""];
    m.autoenablesItems = NO;
    NSString *chosen = selection_of(v);
    BOOL some = trimmed(chosen).length > 0;
    if (some) {
        add(m, look_up_title(chosen), @selector(bnLookUp:), v, YES);
        part(m);
    }
    if (bn_types(v)) {
        /* Without a word from the app about its text nobody knows whether something is selected. */
        BOOL cuts = !v->told_text || chosen.length, writes = !v->access.read_only;
        add(m, word(@"Cut"), @selector(cut:), v, cuts && writes);
        add(m, word(@"Copy"), @selector(copy:), v, cuts);
        add(m, word(@"Paste"), @selector(paste:), v, writes);
        part(m);
    } else {
        add(m, word(@"Copy"), @selector(copy:), v, chosen.length > 0);
    }
    add(m, word(@"Select All"), @selector(selectAll:), v, YES);
    if (some) {
        part(m);
        add(m, [word(@"Share") stringByAppendingString:@"\u2026"], @selector(bnShare:), v, YES);
    }
    if (v->text) {
        part(m);
        NSMenu *speech = [[NSMenu alloc] initWithTitle:@""];
        speech.autoenablesItems = NO;
        add(speech, speech_word(@selector(startSpeaking:), @"Start Speaking"), @selector(startSpeaking:), v, some);
        add(speech, speech_word(@selector(stopSpeaking:), @"Stop Speaking"), @selector(stopSpeaking:), v, speaker.isSpeaking);
        add(m, speech_word(NULL, @"Speech"), NULL, nil, YES).submenu = speech;
    }
    bn_add_own_items(m, v);
    return m;
}

void bn_open_text_menu(BNView *v, NSEvent *e) {
#ifndef GNUSTEP
    static BOOL told;
    /* Then AppKit adds what other programs do with a text. */
    if (!told) [NSApp registerServicesMenuSendTypes:@[NSPasteboardTypeString] returnTypes:@[]];
    told = YES;
#endif
    [NSMenu popUpContextMenu:bn_text_menu(v) withEvent:e forView:v];
    bn_let_go(e.locationInWindow);
}

@implementation BNView (Menu)
- (void)bnOwnItem:(NSMenuItem *)i {
    NSString *s = edit ? [bn_field_text(self) substringWithRange:NSIntersectionRange(bn_field_caret(self), NSMakeRange(0, bn_field_text(self).length))] : selection_of(self);
    bn_say(self, (BnEvent){.kind = BN_EV_MENU_ITEM, .text = [NSString stringWithFormat:@"%@\x1f%@", i.representedObject, s]});
}
- (void)startSpeaking:(id)sender {
    (void)sender;
    [speaker stopSpeaking];
    speaker = [[NSSpeechSynthesizer alloc] initWithVoice:nil];
    [speaker startSpeakingString:selection_of(self)];
}
- (void)stopSpeaking:(id)sender { (void)sender; [speaker stopSpeaking]; }
#ifdef GNUSTEP
- (void)bnLookUp:(id)sender { (void)sender; }
- (void)bnShare:(id)sender { (void)sender; }
#else
/* Below the first letter of it. */
- (NSRect)bnChosen {
    NSRect in = bn_inside(self);
    return text ? NSOffsetRect([text boxOf:selected], in.origin.x, in.origin.y) : types_at ? type_at : in;
}
- (void)bnLookUp:(id)sender {
    (void)sender;
    NSRect at = self.bnChosen;
    [self showDefinitionForAttributedString:[[NSAttributedString alloc] initWithString:trimmed(selection_of(self))] atPoint:NSMakePoint(NSMinX(at), NSMaxY(at))];
}
- (void)bnShare:(id)sender {
    (void)sender;
    static NSSharingServicePicker *picker;
    picker = [[NSSharingServicePicker alloc] initWithItems:@[selection_of(self)]];
    [picker showRelativeToRect:self.bnChosen ofView:self preferredEdge:NSMinYEdge];
}
/* AppKit asks whoever has the focus for what the services of other programs take. */
- (id)validRequestorForSendType:(NSPasteboardType)send returnType:(NSPasteboardType)back {
    if ([send isEqual:NSPasteboardTypeString] && !back && selection_of(self).length) return self;
    return [super validRequestorForSendType:send returnType:back];
}
- (BOOL)writeSelectionToPasteboard:(NSPasteboard *)board types:(NSArray<NSPasteboardType> *)types {
    if (![types containsObject:NSPasteboardTypeString] || !selection_of(self).length) return NO;
    [board declareTypes:@[NSPasteboardTypeString] owner:nil];
    return [board setString:selection_of(self) forType:NSPasteboardTypeString];
}
#endif
@end
