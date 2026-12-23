/* AppKit host. See native_host.h for the interface.
 *
 * Controls are NSButton, NSTextField and NSSlider inside NSStackViews, so layout, focus, input
 * methods and VoiceOver are AppKit's own. Compile with -fobjc-arc.
 *
 * GNUSTEP is defined only by scripts/check-gnustep.sh, which runs this file on Linux against the
 * GNUstep version of AppKit. GNUstep has no Auto Layout anchors, so sizing is not covered there. */
#import <AppKit/AppKit.h>

#include "native_host.h"

#ifdef GNUSTEP
#define NSEventMaskAny NSAnyEventMask
#define NSButtonTypeMomentaryPushIn NSMomentaryPushInButton
#define NSButtonTypeSwitch NSSwitchButton
#define NSBezelStyleRounded NSRoundedBezelStyle
#elif !__has_feature(objc_arc)
#error "compile appkit.m with -fobjc-arc"
#endif

@interface BNEntry : NSObject {
  @public
    uint64_t ident, parent;
    uint32_t kind;
    BOOL grow;
    NSView *view;
    NSLayoutConstraint *cross; /* stretches the view across its column */
}
@end
@implementation BNEntry
@end

@interface BNEvent : NSObject {
  @public
    uint32_t kind;
    uint64_t ident;
    double number;
    NSString *text;
}
@end
@implementation BNEvent
@end

static NSWindow *window;
static NSStackView *root;
static NSMutableDictionary *entries; /* NSNumber id -> BNEntry */
static NSMutableArray *events;
static BOOL taken; /* the first of `events` is the one bn_next returned last */

static NSNumber *keyOf(uint64_t ident) { return [NSNumber numberWithUnsignedLongLong:ident]; }
static BNEntry *entryOf(uint64_t ident) { return [entries objectForKey:keyOf(ident)]; }

static NSString *stringOf(const uint8_t *text, size_t len) {
    NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
    return s ? s : @"";
}

/* What a field shows. While it is being edited, the text lives in the window's field editor. */
static NSString *textOf(NSTextField *f) {
    NSText *editor = [f currentEditor];
    return editor ? [NSString stringWithString:[editor string]] : [f stringValue];
}

/* ---- events ---- */

static BNEvent *current(void) { return [events objectAtIndex:0]; }

static void push(uint32_t kind, uint64_t ident, double number, NSString *text) {
    BNEvent *ev = [[BNEvent alloc] init];
    ev->kind = kind;
    ev->ident = ident;
    ev->number = number;
    ev->text = [text copy];
    [events addObject:ev];
}

/* Target of every control. AppKit sends actions and text changes only for what the user does, so
 * updates made by the app never come back as events. */
@interface BNTarget : NSObject <NSWindowDelegate, NSTextFieldDelegate>
@end

@implementation BNTarget
- (BNEntry *)entryFor:(id)view {
    for (BNEntry *e in [entries allValues]) {
        if (e->view == view) return e;
    }
    return nil;
}
- (void)press:(id)sender {
    BNEntry *e = [self entryFor:sender];
    if (e) push(BN_EV_PRESS, e->ident, 0, nil);
}
- (void)toggle:(id)sender {
    BNEntry *e = [self entryFor:sender];
    if (e) push(BN_EV_TOGGLE, e->ident, [(NSButton *)sender state] != 0, nil);
}
- (void)slide:(id)sender {
    BNEntry *e = [self entryFor:sender];
    if (e) push(BN_EV_NUMBER, e->ident, [(NSSlider *)sender doubleValue], nil);
}
- (void)controlTextDidChange:(NSNotification *)note {
    BNEntry *e = [self entryFor:[note object]];
    if (e) push(BN_EV_TEXT, e->ident, 0, textOf((NSTextField *)e->view));
}
- (BOOL)windowShouldClose:(id)sender {
    (void)sender;
    push(BN_EV_CLOSE, 0, 0, nil);
    return NO; /* the app closes the window with bn_close */
}
@end

static BNTarget *target;

uint32_t bn_next(uint32_t block) {
    @autoreleasepool {
        if (taken) [events removeObjectAtIndex:0];
        while ([events count] == 0) {
            NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                             untilDate:block ? [NSDate distantFuture] : [NSDate distantPast]
                                                inMode:NSDefaultRunLoopMode
                                               dequeue:YES];
            if (ev) [NSApp sendEvent:ev];
            else if (!block) break;
        }
        taken = [events count] > 0;
        return taken ? current()->kind : BN_EV_NONE;
    }
}

uint64_t bn_event_id(void) { return taken ? current()->ident : 0; }
double bn_event_number(void) { return taken ? current()->number : 0; }

size_t bn_event_text_len(void) {
    return taken ? [current()->text lengthOfBytesUsingEncoding:NSUTF8StringEncoding] : 0;
}

void bn_event_text(uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSData *d = taken ? [current()->text dataUsingEncoding:NSUTF8StringEncoding] : nil;
        if (d) [d getBytes:out length:MIN(cap, (size_t)[d length])];
    }
}

/* ---- window ---- */

static NSStackView *makeStack(BOOL row) {
    NSStackView *s = [[NSStackView alloc] initWithFrame:NSZeroRect];
    [s setOrientation:row ? NSUserInterfaceLayoutOrientationHorizontal : NSUserInterfaceLayoutOrientationVertical];
    [s setAlignment:row ? NSLayoutAttributeCenterY : NSLayoutAttributeLeading];
    [s setSpacing:0];
#ifndef GNUSTEP
    [s setDistribution:NSStackViewDistributionFill];
    [s setTranslatesAutoresizingMaskIntoConstraints:NO];
#endif
    return s;
}

/* A regular app needs a menu for Quit and for the editing shortcuts in text fields. */
static void makeMenu(NSString *title) {
    NSMenu *bar = [[NSMenu alloc] initWithTitle:@""];
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"" action:NULL keyEquivalent:@""];
    NSMenu *app = [[NSMenu alloc] initWithTitle:title];
    [app addItemWithTitle:[@"Quit " stringByAppendingString:title] action:@selector(performClose:) keyEquivalent:@"q"];
    [appItem setSubmenu:app];
    [bar addItem:appItem];
    NSMenuItem *editItem = [[NSMenuItem alloc] initWithTitle:@"" action:NULL keyEquivalent:@""];
    NSMenu *edit = [[NSMenu alloc] initWithTitle:@"Edit"];
    [edit addItemWithTitle:@"Undo" action:NSSelectorFromString(@"undo:") keyEquivalent:@"z"];
    [edit addItemWithTitle:@"Redo" action:NSSelectorFromString(@"redo:") keyEquivalent:@"Z"];
    [edit addItem:[NSMenuItem separatorItem]];
    [edit addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [edit addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [edit addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [edit addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    [editItem setSubmenu:edit];
    [bar addItem:editItem];
    [NSApp setMainMenu:bar];
}

uint32_t bn_open(const uint8_t *title, size_t title_len, uint32_t width, uint32_t height) {
    @autoreleasepool {
        if (window) return 0;
        [NSApplication sharedApplication];
#ifndef GNUSTEP
        if ([[NSScreen screens] count] == 0) return 0;
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
#endif
        NSString *name = stringOf(title, title_len);
        makeMenu(name);
        [NSApp finishLaunching];
        entries = [[NSMutableDictionary alloc] init];
        events = [[NSMutableArray alloc] init];
        target = [[BNTarget alloc] init];
        window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
                                             styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                       NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                               backing:NSBackingStoreBuffered
                                                 defer:NO];
        [window setReleasedWhenClosed:NO];
        [window setTitle:name];
        [window setDelegate:target];
        /* The window's own column holds whatever is declared at the top of the tree. */
        root = makeStack(NO);
#ifdef GNUSTEP
        [window setContentView:root];
#else
        NSView *content = [window contentView];
        [content addSubview:root];
        [NSLayoutConstraint activateConstraints:@[
            [root.topAnchor constraintEqualToAnchor:content.topAnchor],
            [root.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
            [root.trailingAnchor constraintEqualToAnchor:content.trailingAnchor],
            [root.bottomAnchor constraintLessThanOrEqualToAnchor:content.bottomAnchor],
        ]];
        /* Fill the window when something inside grows, and otherwise stay at the top. */
        NSLayoutConstraint *fill = [root.bottomAnchor constraintEqualToAnchor:content.bottomAnchor];
        fill.priority = NSLayoutPriorityDefaultLow - 1;
        fill.active = YES;
#endif
        [window center];
        [window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        return 1;
    }
}

void bn_close(void) {
    @autoreleasepool {
        [window setDelegate:nil];
        [window close];
        window = nil;
        root = nil;
        entries = nil;
        events = nil;
        taken = NO;
    }
}

/* ---- widgets ---- */

static NSStackView *stackOf(uint64_t ident) {
    if (ident == 0) return root;
    BNEntry *e = entryOf(ident);
    return e && e->kind <= BN_ROW ? (NSStackView *)e->view : nil;
}

static BOOL isRow(NSStackView *s) { return [s orientation] == NSUserInterfaceLayoutOrientationHorizontal; }

/* `grow` works along the parent. Across a column, text and buttons keep their own size and
 * everything else is as wide as the column. */
static void place(BNEntry *e) {
#ifndef GNUSTEP
    NSStackView *stack = stackOf(e->parent);
    BOOL row = isRow(stack);
    BOOL wide = e->kind == BN_FIELD || e->kind == BN_SLIDER;
    NSLayoutConstraintOrientation along =
        row ? NSLayoutConstraintOrientationHorizontal : NSLayoutConstraintOrientationVertical;
    BOOL grows = e->grow && (row || !wide);
    [e->view setContentHuggingPriority:grows ? 1 : NSLayoutPriorityDefaultHigh forOrientation:along];
    if (e->kind <= BN_ROW) {
        /* A stack hugs its content by a priority of its own. */
        [(NSStackView *)e->view setHuggingPriority:grows ? 1 : NSLayoutPriorityDefaultHigh forOrientation:along];
    }
    e->cross.active = NO;
    e->cross = nil;
    if (!row && (wide || e->kind <= BN_ROW)) {
        NSEdgeInsets in = stack.edgeInsets;
        e->cross = [e->view.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-(in.left + in.right)];
        e->cross.active = YES;
    }
#else
    (void)e;
#endif
}

static void insertAfter(NSStackView *stack, NSView *view, uint64_t after) {
    BNEntry *sibling = after ? entryOf(after) : nil;
    NSUInteger at = 0;
    if (sibling) {
        NSUInteger i = [[stack arrangedSubviews] indexOfObject:sibling->view];
        if (i != NSNotFound) at = i + 1;
    }
    [stack insertArrangedSubview:view atIndex:at];
}

static NSButton *makeButton(NSButtonType type, SEL action) {
    NSButton *b = [[NSButton alloc] initWithFrame:NSZeroRect];
    [b setButtonType:type];
    if (type == NSButtonTypeMomentaryPushIn) [b setBezelStyle:NSBezelStyleRounded];
    [b setTitle:@""];
    [b setTarget:target];
    [b setAction:action];
    return b;
}

void bn_create(uint64_t ident, uint32_t kind, uint64_t parent, uint64_t after) {
    @autoreleasepool {
        NSStackView *stack = stackOf(parent);
        if (!stack || entryOf(ident)) return;
        BNEntry *e = [[BNEntry alloc] init];
        e->ident = ident;
        e->parent = parent;
        e->kind = kind;
        switch (kind) {
        case BN_COLUMN: e->view = makeStack(NO); break;
        case BN_ROW: e->view = makeStack(YES); break;
        case BN_LABEL: {
            NSTextField *f = [[NSTextField alloc] initWithFrame:NSZeroRect];
            [f setEditable:NO];
            [f setSelectable:NO];
            [f setBordered:NO];
            [f setBezeled:NO];
            [f setDrawsBackground:NO];
            [f setStringValue:@""];
            e->view = f;
            break;
        }
        case BN_BUTTON: e->view = makeButton(NSButtonTypeMomentaryPushIn, @selector(press:)); break;
        case BN_CHECKBOX: e->view = makeButton(NSButtonTypeSwitch, @selector(toggle:)); break;
        case BN_FIELD: {
            NSTextField *f = [[NSTextField alloc] initWithFrame:NSZeroRect];
            [f setStringValue:@""];
            [f setDelegate:target];
            e->view = f;
            break;
        }
        case BN_SLIDER: {
            NSSlider *s = [[NSSlider alloc] initWithFrame:NSZeroRect];
            [s setMinValue:0];
            [s setMaxValue:1];
            [s setContinuous:YES];
            [s setTarget:target];
            [s setAction:@selector(slide:)];
            e->view = s;
            break;
        }
        default: return;
        }
        [entries setObject:e forKey:keyOf(ident)];
        insertAfter(stack, e->view, after);
        place(e);
    }
}

void bn_remove(uint64_t ident) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e) return;
        NSView *view = e->view;
        /* A field being edited would otherwise go on receiving keys. */
        id first = [window firstResponder];
        if ([first isKindOfClass:[NSView class]] && [(NSView *)first isDescendantOf:view]) {
            [window makeFirstResponder:nil];
        }
        for (NSNumber *key in [entries allKeys]) {
            BNEntry *inner = [entries objectForKey:key];
            if ([inner->view isDescendantOf:view]) [entries removeObjectForKey:key];
        }
        [view removeFromSuperview]; /* also leaves the stack's arrangement */
    }
}

void bn_move(uint64_t ident, uint64_t after) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e) return;
        NSStackView *stack = stackOf(e->parent);
        /* The view stays in the window, so a field keeps its focus and cursor. */
        [stack removeArrangedSubview:e->view];
        insertAfter(stack, e->view, after);
    }
}

/* ---- properties ---- */

void bn_set_text(uint64_t ident, const uint8_t *text, size_t len) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e) return;
        NSString *s = stringOf(text, len);
        if (e->kind == BN_LABEL) {
            [(NSTextField *)e->view setStringValue:s];
        } else if (e->kind == BN_BUTTON || e->kind == BN_CHECKBOX) {
            [(NSButton *)e->view setTitle:s];
        } else if (e->kind == BN_FIELD) {
            NSTextField *f = (NSTextField *)e->view;
            if ([textOf(f) isEqualToString:s]) return;
            NSText *editor = [f currentEditor];
            if (editor) {
                /* Going through the editor keeps the focus, and the cursor where the user left it. */
                NSUInteger at = [editor selectedRange].location;
                [editor setString:s];
                [editor setSelectedRange:NSMakeRange(MIN(at, [s length]), 0)];
            } else {
                [f setStringValue:s];
            }
        }
    }
}

void bn_set_hint(uint64_t ident, const uint8_t *text, size_t len) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (e && e->kind == BN_FIELD) [[(NSTextField *)e->view cell] setPlaceholderString:stringOf(text, len)];
    }
}

void bn_set_range(uint64_t ident, double lo, double hi) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e || e->kind != BN_SLIDER) return;
        [(NSSlider *)e->view setMinValue:lo];
        [(NSSlider *)e->view setMaxValue:hi];
    }
}

void bn_set_value(uint64_t ident, double value) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e) return;
        if (e->kind == BN_CHECKBOX) [(NSButton *)e->view setState:value != 0 ? 1 : 0];
        else if (e->kind == BN_SLIDER) [(NSSlider *)e->view setDoubleValue:value];
    }
}

void bn_set_enabled(uint64_t ident, uint32_t on) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (e && e->kind > BN_ROW) [(NSControl *)e->view setEnabled:on != 0];
    }
}

void bn_set_box(uint64_t ident, uint32_t gap, uint32_t pad, uint32_t grow) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e) return;
        e->grow = grow != 0;
        if (e->kind <= BN_ROW) {
            NSStackView *s = (NSStackView *)e->view;
            [s setSpacing:gap];
            [s setEdgeInsets:NSEdgeInsetsMake(pad, pad, pad, pad)];
            /* Their width depends on the padding. */
            for (BNEntry *child in [entries allValues]) {
                if (child->parent == ident) place(child);
            }
        }
        place(e);
    }
}

/* ---- tests ---- */

void bn_probe_press(uint64_t ident) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (e && (e->kind == BN_BUTTON || e->kind == BN_CHECKBOX)) [(NSButton *)e->view performClick:nil];
    }
}

void bn_probe_type(uint64_t ident, const uint8_t *text, size_t len) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e || e->kind != BN_FIELD) return;
        NSTextField *f = (NSTextField *)e->view;
        if (![f currentEditor]) {
            [window makeFirstResponder:f];
            [[f currentEditor] setSelectedRange:NSMakeRange([[f stringValue] length], 0)];
        }
        NSText *editor = [f currentEditor];
        [(NSResponder *)editor insertText:stringOf(text, len)];
    }
}

void bn_probe_slide(uint64_t ident, double value) {
    @autoreleasepool {
        BNEntry *e = entryOf(ident);
        if (!e || e->kind != BN_SLIDER) return;
        NSSlider *s = (NSSlider *)e->view;
        [s setDoubleValue:value];
        [s sendAction:[s action] to:[s target]];
    }
}

static void dump(BNEntry *e, NSStackView *stack, NSMutableString *out) {
    uint32_t kind = e ? e->kind : BN_COLUMN;
    switch (kind) {
    case BN_COLUMN:
    case BN_ROW:
        [out appendString:isRow(stack) ? @"row(" : @"col("];
        for (NSView *v in [stack arrangedSubviews]) {
            BNEntry *child = [target entryFor:v];
            dump(child, child && child->kind <= BN_ROW ? (NSStackView *)v : nil, out);
        }
        [out appendString:@")"];
        return;
    case BN_LABEL: [out appendFormat:@"label[%@]", [(NSTextField *)e->view stringValue]]; break;
    case BN_BUTTON: [out appendFormat:@"button[%@]", [(NSButton *)e->view title]]; break;
    case BN_CHECKBOX:
        [out appendFormat:@"check[%@|%d]", [(NSButton *)e->view title], (int)[(NSButton *)e->view state]];
        break;
    case BN_FIELD: {
        NSText *editor = [(NSTextField *)e->view currentEditor];
        int at = editor ? (int)[editor selectedRange].location : 0;
        [out appendFormat:@"field[%@|%d]", textOf((NSTextField *)e->view), at];
        break;
    }
    case BN_SLIDER: [out appendFormat:@"slider[%.2f]", [(NSSlider *)e->view doubleValue]]; break;
    default: break;
    }
    if (![(NSControl *)e->view isEnabled]) [out appendString:@"-"];
}

size_t bn_probe_dump(uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSMutableString *s = [NSMutableString string];
        if (root) dump(nil, root, s);
        NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
        [d getBytes:out length:MIN(cap, (size_t)[d length])];
        return [d length];
    }
}
