// Ported from nsh crates/nsh-platform-macos/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The clipboard. */
#import "macos.h"
#ifndef GNUSTEP
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif

static NSPasteboard *board(void) { return NSPasteboard.generalPasteboard; }

#ifdef GNUSTEP
#define HTML_TYPE NSHTMLPboardType
#else
#define HTML_TYPE NSPasteboardTypeHTML
#endif

/* Pictures by what they are, those first that others read best. */
static NSArray<NSString *> *picture_types(void) { return @[@"public.png", @"public.jpeg", @"com.compuserve.gif", @"org.webmproject.webp", @"com.microsoft.bmp", @"public.tiff", NSPasteboardTypeTIFF]; }

/* The system's name for a kind of data. A kind of the app's own keeps its name. */
static NSString *type_of(NSString *mime) {
    NSDictionary *all = @{@"text/plain": NSPasteboardTypeString, @"text/html": HTML_TYPE, @"text/rtf": NSPasteboardTypeRTF, @"application/pdf": @"com.adobe.pdf", @"image/png": @"public.png",
                          @"image/jpeg": @"public.jpeg", @"image/gif": @"com.compuserve.gif", @"image/webp": @"org.webmproject.webp", @"image/tiff": @"public.tiff", @"image/bmp": @"com.microsoft.bmp",
                          @"image/svg+xml": @"public.svg-image", @"application/json": @"public.json", @"text/csv": @"public.comma-separated-values-text"};
    NSString *known = all[mime.lowercaseString];
#ifndef GNUSTEP
    if (!known) if (@available(macOS 11.0, *)) { UTType *t = [UTType typeWithMIMEType:mime]; if (t && !t.dynamic) known = t.identifier; }
#endif
    return known ?: mime;
}

static void wrote(NSString *tag, BOOL ok) { if (ok) sys_done(tag); else sys_failed(tag, BN_NO_BROKEN, @"the clipboard did not take it"); }

static void tell_has(NSString *tag, BOOL has) {
    NSMutableData *o = sys_event(BN_TELL_HAS, tag);
    sys_put_u8(o, has);
    sys_tell(o);
}

/* ---- text ---- */

/* The text of a page as another app wrote it, in UTF-8 or with a mark that says UTF-16. */
static NSString *page(NSData *d) {
    const uint8_t *b = d.bytes;
    if (!d.length) return nil;
    BOOL wide = d.length >= 2 && ((b[0] == 0xff && b[1] == 0xfe) || (b[0] == 0xfe && b[1] == 0xff));
    return [[NSString alloc] initWithData:d encoding:wide ? NSUTF16StringEncoding : NSUTF8StringEncoding];
}

/* The page in what Safari and Mail copy: a list of a page and all it needs. */
static NSString *archived(NSData *d) {
    id all = d ? [NSPropertyListSerialization propertyListWithData:d options:NSPropertyListImmutable format:NULL error:NULL] : nil;
    id main = [all isKindOfClass:[NSDictionary class]] ? all[@"WebMainResource"] : nil;
    if (![main isKindOfClass:[NSDictionary class]]) return nil;
    NSData *bytes = main[@"WebResourceData"];
    NSString *encoding = main[@"WebResourceTextEncodingName"];
    if (![bytes isKindOfClass:[NSData class]]) return nil;
    NSString *name = [encoding isKindOfClass:[NSString class]] ? encoding.lowercaseString : @"";
    if ([name isEqual:@"utf-16be"]) return [[NSString alloc] initWithData:bytes encoding:NSUTF16BigEndianStringEncoding];
    if ([name isEqual:@"utf-16le"]) return [[NSString alloc] initWithData:bytes encoding:NSUTF16LittleEndianStringEncoding];
    return page(bytes);
}

static NSString *html_now(void) {
    NSString *html = page([board() dataForType:HTML_TYPE]) ?: [board() stringForType:HTML_TYPE];
    if (html.length || (html = archived([board() dataForType:@"com.apple.webarchive"])).length) return html;
#ifndef GNUSTEP
    /* Apps of the system's own copy rich text. As a page it is what the app can read. */
    NSData *rich = [board() dataForType:NSPasteboardTypeRTFD];
    NSAttributedString *s = rich ? [[NSAttributedString alloc] initWithRTFD:rich documentAttributes:NULL] : nil;
    if (!s && (rich = [board() dataForType:NSPasteboardTypeRTF])) s = [[NSAttributedString alloc] initWithRTF:rich documentAttributes:NULL];
    if (!s.length) return nil;
    NSData *made = [s dataFromRange:NSMakeRange(0, s.length)
                 documentAttributes:@{NSDocumentTypeDocumentAttribute: NSHTMLTextDocumentType, NSCharacterEncodingDocumentAttribute: @(NSUTF8StringEncoding),
                                      NSExcludedElementsDocumentAttribute: @[@"doctype", @"html", @"head", @"body", @"xml", @"style", @"meta", @"title"]}
                              error:NULL];
    return made ? [[NSString alloc] initWithData:made encoding:NSUTF8StringEncoding] : nil;
#else
    return nil;
#endif
}

static void paste_text(NSString *tag) {
    NSString *text = [board() stringForType:NSPasteboardTypeString], *html = html_now();
    NSMutableData *o = sys_event(BN_TELL_TEXT, tag);
    sys_put_u8(o, text || html);
    if (text || html) {
        sys_put_text(o, text ?: @"");
        sys_put_u8(o, html != nil);
        if (html) sys_put_text(o, html);
    }
    sys_tell(o);
}

static void copy_text(NSString *tag, In *in) {
    NSString *text = sys_text(in), *html = sys_maybe_text(in);
    [board() declareTypes:html ? @[NSPasteboardTypeString, HTML_TYPE] : @[NSPasteboardTypeString] owner:nil];
    BOOL ok = [board() setString:text forType:NSPasteboardTypeString];
    if (html) ok = [board() setString:html forType:HTML_TYPE] && ok;
    wrote(tag, ok);
}

/* ---- pictures ---- */

static NSString *picture_there(void) { return [board() availableTypeFromArray:picture_types()]; }

static NSString *type_in(NSData *d) {
    const uint8_t *b = d.bytes;
    if (d.length < 12) return nil;
    if (!memcmp(b, "\x89PNG", 4)) return @"public.png";
    if (!memcmp(b, "\xff\xd8\xff", 3)) return @"public.jpeg";
    if (!memcmp(b, "GIF8", 4)) return @"com.compuserve.gif";
    if (!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) return @"org.webmproject.webp";
    if (!memcmp(b, "BM", 2)) return @"com.microsoft.bmp";
    if (!memcmp(b, "II*\0", 4) || !memcmp(b, "MM\0*", 4)) return NSPasteboardTypeTIFF;
    return nil;
}

static NSData *as_png(NSData *d) {
#ifdef GNUSTEP
    return [[NSBitmapImageRep imageRepWithData:d] representationUsingType:NSPNGFileType properties:@{}];
#else
    return [[NSBitmapImageRep imageRepWithData:d] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
#endif
}

static void tell_picture(NSString *tag, NSData *d) {
    NSString *type = type_in(d);
    /* The system's own screenshots are TIFF, which nothing else reads. */
    if (d && (!type || [type isEqual:@"com.microsoft.bmp"] || [type isEqual:NSPasteboardTypeTIFF])) d = as_png(d);
    NSMutableData *o = sys_event(BN_TELL_IMAGE, tag);
    sys_put_u8(o, d != nil);
    if (d) sys_put_bytes(o, d);
    sys_tell(o);
}

static void paste_picture(NSString *tag) {
    NSString *type = picture_there();
    NSData *d = type ? [board() dataForType:type] : nil;
#ifndef GNUSTEP
    /* A screenshot of a large display takes a while to pack. */
    if (d) { dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ @autoreleasepool { tell_picture(tag, d); } }); return; }
#endif
    tell_picture(tag, d);
}

static void copy_picture(NSString *tag, In *in) {
    NSData *d = sys_bytes(in), *tiff = [(NSBitmapImageRep *)[NSBitmapImageRep imageRepWithData:d] TIFFRepresentation];
    NSString *type = type_in(d);
    if (!type || !tiff) { sys_failed(tag, BN_NO_INVALID, @"this is no picture that can be read"); return; }
    /* Older apps take nothing but the second. */
    BOOL is_tiff = [type isEqual:NSPasteboardTypeTIFF];
    [board() declareTypes:is_tiff ? @[type] : @[type, NSPasteboardTypeTIFF] owner:nil];
    BOOL ok = is_tiff || [board() setData:d forType:type];
    wrote(tag, [board() setData:tiff forType:NSPasteboardTypeTIFF] && ok);
}

/* ---- files and data ---- */

static void copy_files(NSString *tag, In *in) {
    NSArray<NSString *> *paths = sys_texts(in);
    if (!paths.count) { sys_failed(tag, BN_NO_INVALID, @"there are no files to copy"); return; }
    for (NSString *p in paths) if (!p.isAbsolutePath) { sys_failed(tag, BN_NO_INVALID, [NSString stringWithFormat:@"“%@” is not an absolute path", p]); return; }
#ifdef GNUSTEP
    [board() declareTypes:@[NSFilenamesPboardType] owner:nil];
    wrote(tag, [board() setPropertyList:paths forType:NSFilenamesPboardType]);
#else
    NSMutableArray *all = [NSMutableArray array];
    for (NSString *p in paths) [all addObject:[NSURL fileURLWithPath:p]];
    [board() clearContents];
    wrote(tag, [board() writeObjects:all]);
#endif
}

static void paste_files(NSString *tag) {
    NSMutableArray *paths = [NSMutableArray array];
#ifdef GNUSTEP
    [paths addObjectsFromArray:[board() propertyListForType:NSFilenamesPboardType] ?: @[]];
#else
    for (NSURL *u in [board() readObjectsForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}]) {
        /* The Finder names files by number, which holds only as long as they stay where they are. */
        if (u.filePathURL.path) [paths addObject:u.filePathURL.path];
    }
#endif
    NSMutableData *o = sys_event(BN_TELL_FILES, tag);
    sys_put_texts(o, paths);
    sys_tell(o);
}

static void copy_data(NSString *tag, In *in) {
    NSMutableArray<NSString *> *types = [NSMutableArray array];
    NSMutableArray<NSData *> *all = [NSMutableArray array];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) { [types addObject:type_of(sys_text(in))]; [all addObject:sys_bytes(in)]; }
    [board() declareTypes:types owner:nil];
    BOOL ok = types.count > 0;
    for (NSUInteger i = 0; i < types.count; i++) {
        /* AppKit has the encoding of a text to itself. */
        BOOL text = [types[i] isEqual:NSPasteboardTypeString];
        ok = (text ? [board() setString:[[NSString alloc] initWithData:all[i] encoding:NSUTF8StringEncoding] ?: @"" forType:types[i]] : [board() setData:all[i] forType:types[i]]) && ok;
    }
    wrote(tag, ok);
}

static void paste_data(NSString *tag, In *in) {
    NSString *mime = sys_text(in), *type = type_of(mime);
    BOOL text = [type isEqual:NSPasteboardTypeString], there = [board() availableTypeFromArray:@[type]] != nil;
    NSData *d = !there ? nil : text ? [[board() stringForType:type] dataUsingEncoding:NSUTF8StringEncoding] : [board() dataForType:type];
    NSMutableData *o = sys_event(BN_TELL_DATA, tag);
    sys_put_text(o, mime);
    sys_put_u8(o, d != nil);
    if (d) sys_put_bytes(o, d);
    sys_tell(o);
}

void sys_clipboard(uint8_t kind, NSString *tag, In *in) {
    switch (kind) {
    case BN_ASK_COPY: copy_text(tag, in); break;
    case BN_ASK_COPY_IMAGE: copy_picture(tag, in); break;
    case BN_ASK_COPY_FILES: copy_files(tag, in); break;
    case BN_ASK_COPY_DATA: copy_data(tag, in); break;
    case BN_ASK_PASTE: paste_text(tag); break;
    case BN_ASK_PASTE_IMAGE: paste_picture(tag); break;
    case BN_ASK_PASTE_FILES: paste_files(tag); break;
    case BN_ASK_PASTE_DATA: paste_data(tag, in); break;
    /* The types say so without reading, of which newer systems tell the person. */
    case BN_ASK_HAS_TEXT: tell_has(tag, [board() availableTypeFromArray:@[NSPasteboardTypeString]] != nil); break;
    case BN_ASK_HAS_IMAGE: tell_has(tag, picture_there() != nil); break;
    default: break;
    }
}
