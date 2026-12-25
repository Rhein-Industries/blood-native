// Ported from nsh crates/nsh-platform-apple/src/picked_image.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Pictures that the user picked, made ready: upright, no larger than asked, in a format that everybody reads. */
#import "apple.h"
#ifndef GNUSTEP
#import <ImageIO/ImageIO.h>
#include <math.h>

SysPick sys_pick(In *in) {
    /* In this order, which the braces of an initializer keep. */
    SysPick p = {sys_u32(in), sys_u32(in), sys_maybe(in), sys_u8(in) != 0};
    return p;
}

/* Those that every program and browser reads. */
static NSString *mime_of(NSString *type) {
    NSDictionary *all = @{@"public.jpeg": @"image/jpeg", @"public.png": @"image/png", @"com.compuserve.gif": @"image/gif", @"org.webmproject.webp": @"image/webp", @"public.heic": @"image/heic",
                          @"public.heif": @"image/heif", @"public.heics": @"image/heif", @"public.avif": @"image/avif", @"public.tiff": @"image/tiff", @"com.microsoft.bmp": @"image/bmp"};
    return all[type] ?: @"application/octet-stream";
}

NSArray *sys_prepare(NSURL *from, SysPick pick) {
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

void sys_tell_pictures(NSString *tag, NSArray<NSArray *> *ready, NSUInteger asked) {
    if (asked && !ready.count) { sys_failed(tag, BN_NO_INVALID, @"none of these files is a picture that can be read"); return; }
    NSMutableData *o = sys_event(BN_TELL_PICTURES, tag);
    sys_put_u32(o, (uint32_t)ready.count);
    for (NSArray *r in ready) {
        for (NSUInteger i = 0; i < 3; i++) sys_put_text(o, r[i]);
        for (NSUInteger i = 3; i < 5; i++) sys_put_u32(o, [r[i] unsignedIntValue]);
    }
    sys_tell(o);
}
#endif
