// Ported from nsh crates/nsh-platform-macos/src/{global_shortcut,input,keymap}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Shortcuts that work in every app: the hot keys of Carbon, for which AppKit has nothing in place and which
 * need no permission. A letter is the key that types it on the person's keyboard, so it stays that letter on
 * Dvorak. */
#import "macos.h"
#ifndef GNUSTEP
#import <Carbon/Carbon.h>
#endif

NSString *sys_keys_label(uint8_t mods, NSString *key) {
    NSDictionary *names = @{@"enter": @"↩", @"escape": @"⎋", @"tab": @"⇥", @"backspace": @"⌫", @"delete": @"⌦", @"space": @"Space", @"up": @"↑", @"down": @"↓", @"left": @"←", @"right": @"→",
                            @"home": @"↖", @"end": @"↘", @"pageup": @"⇞", @"pagedown": @"⇟", @"insert": @"Help", @"print": @"F13"};
    return [NSString stringWithFormat:@"%@%@%@%@%@", mods & 1 ? @"⌃" : @"", mods & 2 ? @"⌥" : @"", mods & 4 ? @"⇧" : @"", mods & 8 ? @"⌘" : @"", names[key] ?: key.uppercaseString];
}

#ifndef GNUSTEP
enum { NO_KEY = 0xffff, SIGNATURE = 'Blud' };

/* What the keys type on a keyboard from the US, by their numbers. */
static const char us[] = "asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.\0\0`";

static uint32_t letter_code(unichar c) {
    TISInputSourceRef source = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
    CFDataRef data = source ? TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData) : NULL;
    uint32_t found = NO_KEY;
    for (uint16_t code = 0; data && code < 128 && found == NO_KEY; code++) {
        UInt32 dead = 0;
        UniCharCount n = 0;
        UniChar typed[4];
        OSStatus s = UCKeyTranslate((const UCKeyboardLayout *)CFDataGetBytePtr(data), code, kUCKeyActionDisplay, 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysMask, &dead, 4, &n, typed);
        if (s == noErr && n == 1 && [[NSString stringWithCharacters:typed length:1].lowercaseString characterAtIndex:0] == c) found = code;
    }
    if (source) CFRelease(source);
    for (uint32_t i = 0; found == NO_KEY && i < sizeof us - 1; i++) if (us[i] && us[i] == c) found = i;
    return found;
}

static uint32_t key_code(NSString *key) {
    static const struct { const char *name; uint32_t code; } keys[] = {{"enter", 36}, {"escape", 53}, {"tab", 48}, {"backspace", 51}, {"delete", 117}, {"insert", 114}, {"space", 49}, {"up", 126}, {"down", 125},
        {"left", 123}, {"right", 124}, {"home", 115}, {"end", 119}, {"pageup", 116}, {"pagedown", 121}, {"print", 105}};
    static const uint32_t functions[] = {122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 103, 111, 105, 107, 113, 106, 64, 79, 80, 90};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if ([key isEqual:@(keys[i].name)]) return keys[i].code;
    if (key.length > 1 && [key hasPrefix:@"f"]) {
        NSInteger n = [key substringFromIndex:1].integerValue;
        return n >= 1 && n <= 20 ? functions[n - 1] : NO_KEY;
    }
    return key.length == 1 ? letter_code([key.lowercaseString characterAtIndex:0]) : NO_KEY;
}

typedef struct { EventHotKeyRef key; uint32_t number; } Hot;
static NSMutableDictionary<NSString *, NSValue *> *all;

static OSStatus pressed(EventHandlerCallRef call, EventRef e, void *data) {
    (void)call, (void)data;
    EventHotKeyID id_ = {0, 0};
    OSStatus s = GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof id_, NULL, &id_);
    if (s != noErr) return s;
    if (id_.signature != SIGNATURE) return eventNotHandledErr;
    for (NSString *tag in all) {
        Hot h;
        [all[tag] getValue:&h];
        if (h.number == id_.id) sys_tell(sys_event(BN_TELL_SHORTCUT_PRESSED, tag));
    }
    return noErr;
}

static void drop(NSString *tag) {
    Hot h;
    if (!all[tag]) return;
    [all[tag] getValue:&h];
    UnregisterEventHotKey(h.key);
    [all removeObjectForKey:tag];
}

static void take(NSString *tag, In *in) {
    static uint32_t last;
    static BOOL listens;
    uint8_t mods = sys_u8(in);
    NSString *key = sys_text(in);
    uint32_t code = key_code(key);
    drop(tag);
    if (code == NO_KEY) { sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"no key here is “%@”", key]); return; }
    if (!listens) {
        EventTypeSpec what = {kEventClassKeyboard, kEventHotKeyPressed};
        listens = InstallEventHandler(GetApplicationEventTarget(), pressed, 1, &what, NULL, NULL) == noErr;
    }
    Hot h = {NULL, ++last};
    EventHotKeyID id_ = {SIGNATURE, h.number};
    uint32_t flags = (mods & 1 ? controlKey : 0) | (mods & 2 ? optionKey : 0) | (mods & 4 ? shiftKey : 0) | (mods & 8 ? cmdKey : 0);
    if (!listens || RegisterEventHotKey(code, flags, id_, GetApplicationEventTarget(), kEventHotKeyExclusive, &h.key) != noErr) {
        sys_failed(tag, BN_NO_DENIED, [NSString stringWithFormat:@"another app has %@", sys_keys_label(mods, key)]);
        return;
    }
    if (!all) all = [NSMutableDictionary dictionary];
    all[tag] = [NSValue valueWithBytes:&h objCType:@encode(Hot)];
    NSMutableData *o = sys_event(BN_TELL_SHORTCUT_READY, tag);
    sys_put_text(o, sys_keys_label(mods, key));
    sys_tell(o);
}

void sys_keys(uint8_t kind, NSString *tag, In *in) {
    if (kind == BN_ASK_SHORTCUT) { take(tag, in); return; }
    drop(tag);
    sys_done(tag);
}
void sys_keys_stop(void) { for (NSString *tag in all.allKeys) drop(tag); }
#else
void sys_keys(uint8_t kind, NSString *tag, In *in) { (void)kind, (void)in; sys_none(tag, @"shortcuts for every app"); }
void sys_keys_stop(void) {}
#endif
