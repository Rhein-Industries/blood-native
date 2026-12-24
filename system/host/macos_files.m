// Ported from nsh crates/nsh-platform-macos/src/{file_requests,picker,panels}.rs and crates/nsh-platform-apple/src/picked_image.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Dialogs for files, folders and pictures, what the Finder and the Trash do, and the files used lately. */
#import "macos.h"
#include <math.h>
#ifndef GNUSTEP
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif

/* A type of files for each extension; one that the system does not know still has one of its own. */
static void offer(NSSavePanel *p, NSArray<NSString *> *extensions) {
    if (!extensions.count) return;
#ifndef GNUSTEP
    if (@available(macOS 11.0, *)) {
        NSMutableArray<UTType *> *types = [NSMutableArray array];
        for (NSString *e in extensions) { UTType *t = [UTType typeWithFilenameExtension:e]; if (t) [types addObject:t]; }
        p.allowedContentTypes = types;
        return;
    }
#endif
    p.allowedFileTypes = extensions;
}

static NSMutableArray<NSSavePanel *> *open_panels;

/* The app is gone, and nobody is left to choose for. */
void sys_files_stop(void) {
    NSArray<NSSavePanel *> *all = [open_panels copy];
    [open_panels removeAllObjects];
    for (NSSavePanel *p in all) [p cancel:nil];
}

/* Calls `then` with what was chosen, which is nothing if the person cancelled. */
static void show(NSSavePanel *p, void (^then)(NSArray<NSURL *> *chosen)) {
    if (!open_panels) open_panels = [NSMutableArray array];
    [open_panels addObject:p];
    void (^closed)(NSInteger) = ^(NSInteger response) {
        if (![open_panels containsObject:p]) return;
        [open_panels removeObject:p];
        NSArray<NSURL *> *all = @[];
        if (response == NSModalResponseOK) all = [p isKindOfClass:[NSOpenPanel class]] ? ((NSOpenPanel *)p).URLs : p.URL ? @[p.URL] : @[];
        then(all);
    };
    NSWindow *w = sys_sheet_window();
    if (w) [p beginSheetModalForWindow:w completionHandler:closed]; else [p beginWithCompletionHandler:closed];
}

static void tell_files(NSString *tag, NSArray<NSURL *> *all) {
    NSMutableArray *paths = [NSMutableArray array];
    for (NSURL *u in all) if (u.path) [paths addObject:u.path];
    NSMutableData *o = sys_event(BN_TELL_FILES, tag);
    sys_put_texts(o, paths);
    sys_tell(o);
}

static void dialog(uint8_t kind, NSString *tag, In *in) {
    BOOL opens = kind == BN_ASK_OPEN;
    NSString *title = sys_text(in), *button = sys_text(in), *folder = sys_text(in), *name = sys_text(in);
    NSMutableArray *extensions = [NSMutableArray array];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) {
        /* The panels have no names for them, and take all there are. */
        sys_text(in);
        [extensions addObjectsFromArray:sys_texts(in)];
    }
    NSSavePanel *p = opens ? NSOpenPanel.openPanel : NSSavePanel.savePanel;
    p.canCreateDirectories = YES;
    if (opens) {
        BOOL folders = sys_u8(in) != 0, several = sys_u8(in) != 0;
        NSOpenPanel *o = (NSOpenPanel *)p;
        o.canChooseFiles = !folders;
        o.canChooseDirectories = folders;
        o.canCreateDirectories = folders;
        o.allowsMultipleSelection = several;
        if (folders) [extensions removeAllObjects];
    } else if (name.length) {
        p.nameFieldStringValue = name;
    }
#ifndef GNUSTEP
    /* A sheet has no title bar. */
    if (title.length) p.message = title;
#endif
    if (title.length) p.title = title;
    if (button.length) p.prompt = button;
    if (folder.length) p.directoryURL = [NSURL fileURLWithPath:folder];
    offer(p, extensions);
    show(p, ^(NSArray<NSURL *> *all) { tell_files(tag, all); });
}

static BOOL is_there(NSString *tag, NSString *path) {
    if ([NSFileManager.defaultManager fileExistsAtPath:path]) return YES;
    sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"“%@” does not exist", path]);
    return NO;
}

void sys_files(uint8_t kind, NSString *tag, In *in) {
    if (kind == BN_ASK_OPEN || kind == BN_ASK_SAVE) { dialog(kind, tag, in); return; }
    NSString *what = sys_text(in);
    if (kind == BN_ASK_OPEN_URL) {
        NSURL *u = [NSURL URLWithString:what];
        if (!u.scheme.length) sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"“%@” is not an address", what]);
        else if ([NSWorkspace.sharedWorkspace openURL:u]) sys_done(tag);
        else sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"no app opens “%@”", what]);
        return;
    }
    if (!is_there(tag, what)) return;
    NSURL *u = [NSURL fileURLWithPath:what];
    NSError *e = nil;
    switch (kind) {
    case BN_ASK_OPEN_PATH:
        if ([NSWorkspace.sharedWorkspace openURL:u]) sys_done(tag);
        else sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"no app opens “%@”", what]);
        break;
    case BN_ASK_REVEAL:
#ifndef GNUSTEP
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[u]];
#else
        [NSWorkspace.sharedWorkspace selectFile:what inFileViewerRootedAtPath:@""];
#endif
        sys_done(tag);
        break;
    default:
#ifndef GNUSTEP
        if ([NSFileManager.defaultManager trashItemAtURL:u resultingItemURL:NULL error:&e]) sys_done(tag); else sys_failed_with(tag, e);
#else
        (void)e;
        sys_none(tag, @"trash");
#endif
        break;
    }
}

/* ---- pictures ---- */

#ifndef GNUSTEP
/* Those that every program and browser reads. */
static NSString *mime_of(NSString *type) {
    NSDictionary *all = @{@"public.jpeg": @"image/jpeg", @"public.png": @"image/png", @"com.compuserve.gif": @"image/gif", @"org.webmproject.webp": @"image/webp", @"public.heic": @"image/heic",
                          @"public.heif": @"image/heif", @"public.heics": @"image/heif", @"public.avif": @"image/avif", @"public.tiff": @"image/tiff", @"com.microsoft.bmp": @"image/bmp"};
    return all[type] ?: @"application/octet-stream";
}

typedef struct { uint32_t limit, largest; double quality; BOOL keeps; } Pick;

/* The picture in a file made ready: its path, name, type, width and height. nil if it cannot be read. */
static NSArray *prepare(NSURL *from, Pick pick) {
    CGImageSourceRef source = CGImageSourceCreateWithURL((__bridge CFURLRef)from, NULL);
    if (!source) return nil;
    NSArray *out = nil;
    /* A file may hold several, such as a photo with small ones of it. */
    size_t at = CGImageSourceGetPrimaryImageIndex(source);
    NSDictionary *about = CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source, at, NULL));
    NSString *type = (__bridge NSString *)CGImageSourceGetType(source), *mime = mime_of(type), *name = from.lastPathComponent;
    uint32_t w = [about[(__bridge NSString *)kCGImagePropertyPixelWidth] unsignedIntValue], h = [about[(__bridge NSString *)kCGImagePropertyPixelHeight] unsignedIntValue];
    int turned = [about[(__bridge NSString *)kCGImagePropertyOrientation] intValue];
    /* From 5 on it lies on its side. */
    if (turned >= 5) { uint32_t x = w; w = h; h = x; }
    BOOL jpeg = [mime isEqual:@"image/jpeg"], common = jpeg || [@[@"image/png", @"image/gif", @"image/webp"] containsObject:mime];
    BOOL too_large = pick.largest && MAX(w, h) > pick.largest;
    if (w && h && !too_large && turned <= 1 && (common || pick.keeps) && !(jpeg && !isnan(pick.quality))) {
        out = @[from.path, name, mime, @(w), @(h)];
    } else if (w && h) {
        NSArray *writes = CFBridgingRelease(CGImageDestinationCopyTypeIdentifiers());
        NSString *into = [mime isEqual:@"image/png"] ? type : pick.keeps && [writes containsObject:type] ? type : @"public.jpeg";
        NSString *ending = [into isEqual:type] ? name.pathExtension : @"jpg";
        NSString *folder = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
        name = [name.stringByDeletingPathExtension stringByAppendingPathExtension:ending] ?: name;
        NSURL *to = [NSURL fileURLWithPath:[folder stringByAppendingPathComponent:name]];
        [NSFileManager.defaultManager createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:NULL];
        /* This also turns it upright. */
        NSDictionary *how = @{(__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways: @YES, (__bridge NSString *)kCGImageSourceCreateThumbnailWithTransform: @YES,
                              (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize: @(too_large ? pick.largest : MAX(w, h))};
        CGImageRef image = CGImageSourceCreateThumbnailAtIndex(source, at, (__bridge CFDictionaryRef)how);
        CGImageDestinationRef file = image ? CGImageDestinationCreateWithURL((__bridge CFURLRef)to, (__bridge CFStringRef)into, 1, NULL) : NULL;
        if (file) {
            CGImageDestinationAddImage(file, image, (__bridge CFDictionaryRef)@{(__bridge NSString *)kCGImageDestinationLossyCompressionQuality: @(isnan(pick.quality) ? 0.9 : MIN(MAX(pick.quality, 0), 1))});
            if (CGImageDestinationFinalize(file)) out = @[to.path, name, mime_of(into), @(CGImageGetWidth(image)), @(CGImageGetHeight(image))];
            CFRelease(file);
        }
        if (image) CGImageRelease(image);
    }
    CFRelease(source);
    return out;
}
#endif

void sys_pictures(NSString *tag, In *in) {
#ifdef GNUSTEP
    (void)in;
    sys_none(tag, @"way to turn pictures");
#else
    Pick pick = {sys_u32(in), sys_u32(in), sys_maybe(in), sys_u8(in) != 0};
    NSOpenPanel *p = NSOpenPanel.openPanel;
    p.allowsMultipleSelection = pick.limit > 1;
    if (@available(macOS 11.0, *)) p.allowedContentTypes = @[UTTypeImage];
    else p.allowedFileTypes = NSImage.imageTypes;
    show(p, ^(NSArray<NSURL *> *all) {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            NSMutableData *o = sys_event(BN_TELL_PICTURES, tag);
            NSMutableArray<NSArray *> *ready = [NSMutableArray array];
            for (NSURL *u in all) {
                @autoreleasepool {
                    NSArray *one = ready.count < pick.limit ? prepare(u, pick) : nil;
                    if (one) [ready addObject:one];
                }
            }
            if (all.count && !ready.count) { sys_failed(tag, BN_NO_INVALID, @"none of these files is a picture that can be read"); return; }
            sys_put_u32(o, (uint32_t)ready.count);
            for (NSArray *r in ready) {
                for (NSUInteger i = 0; i < 3; i++) sys_put_text(o, r[i]);
                for (NSUInteger i = 3; i < 5; i++) sys_put_u32(o, [r[i] unsignedIntValue]);
            }
            sys_tell(o);
        });
    });
#endif
}

/* ---- files used lately ---- */

static NSString *kind_of(NSURL *u) {
#ifndef GNUSTEP
    if (@available(macOS 11.0, *)) return [UTType typeWithFilenameExtension:u.pathExtension].preferredMIMEType ?: @"";
#else
    (void)u;
#endif
    return @"";
}

void sys_recent(NSString *tag, In *in) {
    enum { NOTHING, ADD, FORGET, CLEAR };
    /* Also of use to an app without documents of AppKit's: the list is the system's, and in the Dock. */
    NSDocumentController *c = NSDocumentController.sharedDocumentController;
    uint8_t change = sys_u8(in);
    NSString *path = change == ADD || change == FORGET ? sys_text(in) : nil;
    if (path && !path.isAbsolutePath) { sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"“%@” is not an absolute path", path]); return; }
    if (change == ADD) [c noteNewRecentDocumentURL:[NSURL fileURLWithPath:path]];
    if (change == CLEAR) [c clearRecentDocuments:nil];
    if (change == FORGET) {
        /* One alone cannot be taken out: the others are put back, the oldest first. */
        NSArray<NSURL *> *all = [c.recentDocumentURLs copy];
        [c clearRecentDocuments:nil];
        for (NSURL *u in all.reverseObjectEnumerator) if (![u.path isEqual:path]) [c noteNewRecentDocumentURL:u];
    }
    NSMutableArray<NSURL *> *left = [NSMutableArray array];
    for (NSURL *u in c.recentDocumentURLs) if (u.path && [NSFileManager.defaultManager fileExistsAtPath:u.path]) [left addObject:u];
    NSMutableData *o = sys_event(BN_TELL_RECENT, tag);
    sys_put_u32(o, (uint32_t)left.count);
    for (NSURL *u in left) { sys_put_text(o, u.path); sys_put_text(o, kind_of(u)); sys_put_f64(o, 0); /* it does not say when */ }
    sys_tell(o);
}
