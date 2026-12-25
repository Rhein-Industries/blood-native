// Ported from nsh crates/nsh-platform-macos/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Message boxes. One hangs on the window as a sheet while the user sees that. While the window is hidden,
 * minimized or off every screen the box stands for itself, in front, in a loop of AppKit's own: the app
 * goes on meanwhile, only its other windows take nothing. */
#import "macos.h"

@interface BNAlert : NSObject <NSTextFieldDelegate> {
@public
    NSString *tag;
    NSAlert *alert;
    NSTextField *field;
    BOOL needed, selected;
    NSUInteger cancel; /* its button in the order of the app, or NSNotFound */
    NSArray<NSNumber *> *order; /* the app's button behind each of the box */
    id hears; /* hears the key that a button stands for and cannot have itself */
}
@end

static NSMutableArray<BNAlert *> *alone; /* those that stand for themselves, the first of them open */
static BNAlert *open_now;
static BOOL closing; /* the app takes that one back */
static NSMutableArray<BNAlert *> *sheets;

@implementation BNAlert
/* While nothing is in a field that is needed only the cancel button works. */
- (void)look {
    if (!needed) return;
    BOOL empty = !field.stringValue.length;
    for (NSUInteger i = 0; i < alert.buttons.count && i < order.count; i++) ((NSButton *)alert.buttons[i]).enabled = !empty || order[i].unsignedIntegerValue == cancel;
}
- (void)controlTextDidChange:(NSNotification *)n { (void)n; [self look]; }
/* AppKit selects all of a field that gets the focus. Whoever goes on typing wants to be at its end. */
- (void)shown:(NSNotification *)n {
    (void)n;
    [NSNotificationCenter.defaultCenter removeObserver:self];
    if (!selected) field.currentEditor.selectedRange = NSMakeRange(field.stringValue.length, 0);
}
- (void)closed:(NSModalResponse)response {
    [NSNotificationCenter.defaultCenter removeObserver:self];
#ifndef GNUSTEP
    if (hears) [NSEvent removeMonitor:hears];
    hears = nil;
#endif
    NSInteger n = response - NSAlertFirstButtonReturn;
    NSMutableData *o = sys_event(BN_TELL_CHOSEN, tag);
    sys_put_u32(o, n >= 0 && n < (NSInteger)order.count ? order[(NSUInteger)n].unsignedIntValue : BN_SYS_NONE);
    sys_put_text(o, field.stringValue ?: @"");
    sys_tell(o);
}
@end

static void run_alone(void) {
    while (alone.count && !open_now) {
        open_now = alone.firstObject;
        NSModalResponse r = [open_now->alert runModal];
        [open_now->alert.window orderOut:nil];
        [open_now closed:r];
        if (closing) sys_done(open_now->tag);
        closing = NO;
        [alone removeObject:open_now];
        open_now = nil;
    }
}

void sys_alert(NSString *tag, In *in) {
    NSString *title = sys_text(in), *text = sys_text(in);
    NSArray<NSString *> *buttons = sys_texts(in);
    uint32_t cancel = sys_u32(in), preferred = sys_u32(in);
#ifdef GNUSTEP
    if (in->at < in->end && *in->at) { sys_none(tag, @"field in its message boxes"); return; }
#endif
    BNAlert *a = [BNAlert new];
    a->tag = tag;
    a->alert = [NSAlert new];
    /* Without a text of its own AppKit writes "Alert". */
    a->alert.messageText = title.length ? title : text;
    a->alert.informativeText = title.length ? text : @"";
    a->cancel = cancel < buttons.count ? cancel : NSNotFound;
    if (sys_u8(in)) {
        NSString *content = sys_text(in), *hint = sys_text(in);
        a->field = [[sys_u8(in) ? [NSSecureTextField class] : [NSTextField class] alloc] initWithFrame:NSMakeRect(0, 0, 230, 24)];
        a->needed = sys_u8(in) != 0;
        a->field.stringValue = content;
        [a->field.cell setPlaceholderString:hint];
        a->field.delegate = a;
#ifndef GNUSTEP
        a->alert.accessoryView = a->field;
#endif
    }
    uint32_t loses = sys_u32(in);
    /* A list of actions is a message box here. */
    sys_u8(in);
    if (sys_u8(in)) for (int i = 0; i < 4; i++) sys_f64(in);
    a->selected = sys_u8(in) != 0;
    /* AppKit puts the first button on the right, and three or more below each other from the top. Read
     * from left to right or from the top they stay as the app has them, but for the cancel button, which people
     * look for on the left or at the foot. Of three or more AppKit moves the one for Enter to the top, so
     * one that is not there already is not given the key. */
    NSMutableArray<NSNumber *> *order = [NSMutableArray array];
    for (NSUInteger i = 0; i < buttons.count; i++) if (i != a->cancel) [order addObject:@(i)];
    if (buttons.count < 3) order = [[order.reverseObjectEnumerator allObjects] mutableCopy];
    if (a->cancel != NSNotFound) [order addObject:@(a->cancel)];
    a->order = order;
    BOOL stays = buttons.count < 3 || (order.count && order[0].unsignedIntegerValue == preferred);
    for (NSNumber *i in order) {
        NSUInteger n = i.unsignedIntegerValue;
        NSButton *b = [a->alert addButtonWithTitle:buttons[n]];
        b.keyEquivalent = n == preferred && stays ? @"\r" : n == a->cancel ? @"\033" : @"";
#ifndef GNUSTEP
        if (@available(macOS 11.0, *)) b.hasDestructiveAction = n == loses;
#else
        (void)loses;
#endif
    }
#ifndef GNUSTEP
    /* Enter for a button that may not have it, or else Escape for one that has Enter, as a button has only
     * one key and the safe answer is often the one for both. */
    if (preferred < buttons.count && (!stays || preferred == a->cancel)) {
        __weak BNAlert *box = a;
        NSUInteger at = [order indexOfObject:@(preferred)];
        NSArray<NSString *> *keys = stays ? @[@"\033"] : @[@"\r", @"\003"];
        a->hears = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent *(NSEvent *e) {
            BNAlert *b = box;
            if (!b || e.window != b->alert.window || ![keys containsObject:e.charactersIgnoringModifiers ?: @""]) return e;
            /* One that an input method waits for is its own. */
            NSResponder *typed = ((NSWindow *)b->alert.window).firstResponder;
            if ([typed isKindOfClass:[NSTextView class]] && ((NSTextView *)typed).hasMarkedText) return e;
            [(NSButton *)b->alert.buttons[at] performClick:nil];
            return nil;
        }];
    }
#endif
    if (a->field) {
        [a->alert.window setInitialFirstResponder:a->field];
        [NSNotificationCenter.defaultCenter addObserver:a selector:@selector(shown:) name:NSWindowDidBecomeKeyNotification object:a->alert.window];
        [a look];
    }
    NSWindow *w = sys_sheet_window();
    if (w) {
        if (!sheets) sheets = [NSMutableArray array];
        [sheets addObject:a];
        [a->alert beginSheetModalForWindow:w completionHandler:^(NSModalResponse r) { if (![sheets containsObject:a]) return; [a closed:r]; [sheets removeObject:a]; }];
        return;
    }
    if (!alone) alone = [NSMutableArray array];
    [alone addObject:a];
    /* Not in the middle of what the app is doing, nor while a menu is open. */
    sys_calmly(^{ run_alone(); });
}

void sys_alert_close(NSString *tag) {
    BNAlert *a = nil;
    for (BNAlert *one in sheets) if ([one->tag isEqual:tag]) a = one;
    if (a) {
        NSWindow *w = a->alert.window;
#ifndef GNUSTEP
        [w.sheetParent endSheet:w returnCode:NSModalResponseAbort];
#else
        [NSApp endSheet:w returnCode:NSModalResponseAbort];
#endif
        /* AppKit may say it only later, and people that press meanwhile are too late. */
        if ([sheets containsObject:a]) { [a closed:NSModalResponseAbort]; [sheets removeObject:a]; }
        sys_done(tag);
        return;
    }
    for (BNAlert *one in alone) if ([one->tag isEqual:tag]) a = one;
    if (!a) { sys_failed(tag, BN_NO_MISSING, @"no message box of this name is open"); return; }
    if (a == open_now) {
        if (NSApp.modalWindow != a->alert.window) { sys_failed(tag, BN_NO_BROKEN, @"something else is open over the message box"); return; }
        /* Its loop ends with the next event, and with it come the answers. */
        closing = YES;
        [NSApp stopModalWithCode:NSModalResponseAbort];
        [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
        return;
    }
    [a closed:NSModalResponseAbort];
    [alone removeObject:a];
    sys_done(tag);
}

/* The program may go on without the app, and nobody is left to answer. */
void sys_alert_stop(void) {
    NSArray<BNAlert *> *all = [sheets copy];
    [sheets removeAllObjects];
#ifndef GNUSTEP
    for (BNAlert *a in all) { NSWindow *w = a->alert.window; [w.sheetParent endSheet:w returnCode:NSModalResponseAbort]; }
#else
    (void)all;
#endif
    NSUInteger open = open_now ? 1 : 0;
    if (alone.count > open) [alone removeObjectsInRange:NSMakeRange(open, alone.count - open)];
}
