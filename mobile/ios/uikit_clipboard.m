// Ported from nsh crates/nsh-platform-ios/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The clipboard: text with the same as HTML, pictures, files, and data of any kind. Reading what another app copied
 * makes iOS ask the user, unless they paste with the system's own menu; asking what is there does not. */
#import "uikit_ask.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

static UIPasteboard *board(void) { return UIPasteboard.generalPasteboard; }

/* The system's name for a kind of data. A kind of the app's own keeps its name. */
static NSString *type_of(NSString *mime) {
    if ([mime.lowercaseString isEqual:@"text/plain"]) return UTTypeUTF8PlainText.identifier;
    UTType *t = [UTType typeWithMIMEType:mime];
    return t && !t.isDynamic ? t.identifier : mime;
}

static BOOL is_a(NSString *type, UTType *what) { return [[UTType typeWithIdentifier:type] conformsToType:what]; }

static void tell_has(NSString *tag, BOOL has) {
    NSMutableData *o = sys_event(BN_TELL_HAS, tag);
    sys_put_u8(o, has);
    sys_tell(o);
}

/* It is there, but iOS does not give it. */
static void refused(NSString *tag) { sys_failed(tag, BN_NO_DENIED, @"the person does not let the app paste"); }

/* ---- text ---- */

/* In UTF-8, or with a mark that says UTF-16, or in what `encoding` names. Bytes that are no letters become marks. */
static NSString *decoded(NSData *d, NSString *encoding) {
    const uint8_t *b = d.bytes;
    BOOL marked = d.length >= 2 && ((b[0] == 0xff && b[1] == 0xfe) || (b[0] == 0xfe && b[1] == 0xff));
    CFStringEncoding named = encoding.length ? CFStringConvertIANACharSetNameToEncoding((__bridge CFStringRef)encoding) : kCFStringEncodingInvalidId;
    NSStringEncoding e = marked ? NSUTF16StringEncoding : named != kCFStringEncodingInvalidId ? CFStringConvertEncodingToNSStringEncoding(named) : NSUTF8StringEncoding;
    if (!d.length) return nil;
    NSString *s = [[NSString alloc] initWithData:d encoding:e];
    if (s) return s;
    [NSString stringEncodingForData:d encodingOptions:@{NSStringEncodingDetectionSuggestedEncodingsKey: @[@(e)], NSStringEncodingDetectionUseOnlySuggestedEncodingsKey: @YES} convertedString:&s usedLossyConversion:NULL];
    return s;
}

/* The page in what Safari and Mail copy. */
static NSString *page_in(NSData *archive) {
    NSDictionary *all = archive ? [NSPropertyListSerialization propertyListWithData:archive options:NSPropertyListImmutable format:NULL error:NULL] : nil;
    NSDictionary *page = [all isKindOfClass:[NSDictionary class]] ? all[@"WebMainResource"] : nil;
    if (![page isKindOfClass:[NSDictionary class]]) return nil;
    id d = page[@"WebResourceData"], e = page[@"WebResourceTextEncodingName"];
    return [d isKindOfClass:[NSData class]] ? decoded(d, [e isKindOfClass:[NSString class]] ? e : nil) : nil;
}

static NSString *rich_as_page(NSData *d, NSString *kind) {
    NSAttributedString *s = d ? [[NSAttributedString alloc] initWithData:d options:@{NSDocumentTypeDocumentOption: kind} documentAttributes:NULL error:NULL] : nil;
    NSData *made = s.length ? [s dataFromRange:NSMakeRange(0, s.length) documentAttributes:@{NSDocumentTypeDocumentAttribute: NSHTMLTextDocumentType, NSCharacterEncodingDocumentAttribute: @(NSUTF8StringEncoding)} error:NULL] : nil;
    return decoded(made, nil);
}

NSString *sys_page_on_board(void) {
    NSString *s = decoded([board() dataForPasteboardType:UTTypeHTML.identifier], nil);
    if (!s.length) s = page_in([board() dataForPasteboardType:UTTypeWebArchive.identifier]);
    if (!s.length) s = rich_as_page([board() dataForPasteboardType:UTTypeFlatRTFD.identifier], NSRTFDTextDocumentType);
    if (!s.length) s = rich_as_page([board() dataForPasteboardType:UTTypeRTF.identifier], NSRTFTextDocumentType);
    return s.length ? s : nil;
}

static void paste_text(NSString *tag) {
    NSString *text = board().string;
    if (!text && board().hasStrings) { refused(tag); return; }
    NSString *html = sys_page_on_board();
    NSMutableData *o = sys_event(BN_TELL_TEXT, tag);
    sys_put_u8(o, text || html);
    if (text || html) {
        sys_put_text(o, text ?: @"");
        sys_put_u8(o, html != nil);
        if (html) sys_put_text(o, html);
    }
    sys_tell(o);
}

/* One thing in both forms, so that every app takes the one it knows. */
static void copy_text(NSString *tag, In *in) {
    NSString *text = sys_text(in), *html = sys_maybe_text(in);
    NSMutableDictionary *item = [NSMutableDictionary dictionaryWithObject:text forKey:UTTypeUTF8PlainText.identifier];
    if (html) item[UTTypeHTML.identifier] = [html dataUsingEncoding:NSUTF8StringEncoding];
    board().items = @[item];
    sys_done(tag);
}

/* ---- pictures ---- */

/* These are handed on as they are, the others as PNG. */
static NSArray<NSString *> *known_pictures(void) { return @[UTTypePNG.identifier, UTTypeJPEG.identifier, UTTypeGIF.identifier, UTTypeWebP.identifier]; }

static NSString *picture_in(NSData *d) {
    const uint8_t *b = d.bytes;
    if (d.length < 12) return nil;
    return !memcmp(b, "\x89PNG", 4) ? known_pictures()[0] : !memcmp(b, "\xff\xd8\xff", 3) ? known_pictures()[1] : !memcmp(b, "GIF8", 4) ? known_pictures()[2]
        : !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4) ? known_pictures()[3] : nil;
}

static void tell_picture(NSString *tag, NSData *d) {
    NSMutableData *o = sys_event(BN_TELL_IMAGE, tag);
    sys_put_u8(o, d != nil);
    if (d) sys_put_bytes(o, d);
    sys_tell(o);
}

static void paste_picture(NSString *tag) {
    if (!board().hasImages) { tell_picture(tag, nil); return; }
    NSData *d = nil;
    for (NSString *type in known_pictures()) if (!d && [board() containsPasteboardTypes:@[type]]) d = [board() dataForPasteboardType:type];
    UIImage *drawn = d ? nil : board().image;
    if (!d && !drawn) { refused(tag); return; }
    if (d) { tell_picture(tag, d); return; }
    /* A large one takes a while to pack. */
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ @autoreleasepool { tell_picture(tag, UIImagePNGRepresentation(drawn)); } });
}

static void copy_picture(NSString *tag, In *in) {
    NSData *d = sys_bytes(in);
    NSString *type = picture_in(d);
    if (!type || ![UIImage imageWithData:d]) { sys_failed(tag, BN_NO_INVALID, @"this is no picture that can be read"); return; }
    [board() setData:d forPasteboardType:type];
    sys_done(tag);
}

/* ---- files ---- */

static void copy_files(NSString *tag, In *in) {
    NSMutableArray<NSItemProvider *> *all = [NSMutableArray array];
    for (NSString *path in sys_texts(in)) {
        NSItemProvider *p = path.isAbsolutePath ? [[NSItemProvider alloc] initWithContentsOfURL:[NSURL fileURLWithPath:path]] : nil;
        if (!p) { sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"“%@” is no file that can be read", path]); return; }
        p.suggestedName = path.lastPathComponent;
        [all addObject:p];
    }
    if (!all.count) { sys_failed(tag, BN_NO_INVALID, @"there are no files to copy"); return; }
    board().itemProviders = all;
    sys_done(tag);
}

/* The type under which an item is a file: anything that is not a text or a link, and a text as well if it has the
 * name of a file. nil if it is none. */
static NSString *file_type(NSItemProvider *p) {
    NSArray<NSString *> *types = p.registeredTypeIdentifiers;
    BOOL named = p.suggestedName.length > 0;
    for (NSString *t in types) if (is_a(t, UTTypeURL) || (!named && is_a(t, UTTypeText))) return nil;
    for (NSString *t in types) if (is_a(t, UTTypeData)) return t;
    return nil;
}

/* What was copied in Files lies on the clipboard as data. The app gets files with it. */
static void paste_files(NSString *tag) {
    NSArray<NSItemProvider *> *items = board().itemProviders;
    NSMutableDictionary<NSNumber *, NSURL *> *found = [NSMutableDictionary dictionary];
    dispatch_group_t all = dispatch_group_create();
    __block NSUInteger wanted = 0;
    [items enumerateObjectsUsingBlock:^(NSItemProvider *p, NSUInteger i, BOOL *stop) {
        (void)stop;
        NSString *type = file_type(p), *name = p.suggestedName;
        if (!type) return;
        wanted++;
        dispatch_group_enter(all);
        [p loadFileRepresentationForTypeIdentifier:type completionHandler:^(NSURL *file, NSError *e) {
            (void)e;
            /* The file is gone when this returns. */
            NSString *whole = !name.length ? file.lastPathComponent : name.pathExtension.length || !file.pathExtension.length ? name : [name stringByAppendingPathExtension:file.pathExtension];
            NSURL *kept = file ? sys_keep(file, whole, NO) : nil;
            if (kept) @synchronized (found) { found[@(i)] = kept; }
            dispatch_group_leave(all);
        }];
    }];
    dispatch_group_notify(all, dispatch_get_main_queue(), ^{
        if (wanted && !found.count) { refused(tag); return; }
        NSMutableArray<NSURL *> *in_order = [NSMutableArray array];
        for (NSUInteger i = 0; i < items.count; i++) if (found[@(i)]) [in_order addObject:found[@(i)]];
        sys_tell_files(tag, in_order);
    });
}

/* ---- data of any kind ---- */

static void copy_data(NSString *tag, In *in) {
    NSMutableDictionary<NSString *, NSData *> *item = [NSMutableDictionary dictionary];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) { NSString *type = type_of(sys_text(in)); item[type] = sys_bytes(in); }
    if (!item.count) { sys_failed(tag, BN_NO_INVALID, @"there is no data to copy"); return; }
    board().items = @[item];
    sys_done(tag);
}

static void paste_data(NSString *tag, In *in) {
    NSString *mime = sys_text(in), *type = type_of(mime);
    BOOL text = [type isEqual:UTTypeUTF8PlainText.identifier], there = text ? board().hasStrings : [board() containsPasteboardTypes:@[type]];
    NSData *d = !there ? nil : text ? [board().string dataUsingEncoding:NSUTF8StringEncoding] : [board() dataForPasteboardType:type];
    if (there && !d) { refused(tag); return; }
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
    case BN_ASK_HAS_TEXT: tell_has(tag, board().hasStrings); break;
    default: tell_has(tag, board().hasImages); break;
    }
}
