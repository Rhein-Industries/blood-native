// Ported from nsh crates/nsh-platform-ios/src/{file_drop,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What comes from other apps, dropped or pasted, and what is dragged out. A file that another app hands over is there only for a
 * moment, so ours gets a copy in a folder of its own among the app's temporary ones, which iOS empties at times. */
#import "uikit_ask.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

/* These two keep the parts of a text apart: see BN_EV_DROP. */
static NSString *clean(NSString *s) {
    if ([s rangeOfString:@"\x1e"].location == NSNotFound && [s rangeOfString:@"\x1f"].location == NSNotFound) return s;
    return [[s stringByReplacingOccurrencesOfString:@"\x1e" withString:@""] stringByReplacingOccurrencesOfString:@"\x1f" withString:@""];
}

@interface BNGoods : NSObject {
@public
    NSMutableArray<NSString *> *links, *kinds;
    NSMutableDictionary<NSNumber *, NSString *> *files; /* by their places, as they may come in any order */
    NSString *text, *html;
}
@end
@implementation BNGoods
- (instancetype)init {
    if ((self = [super init])) { files = [NSMutableDictionary dictionary]; links = [NSMutableArray array]; kinds = [NSMutableArray array]; }
    return self;
}
/* `flags` as of BN_GOODS_FILE. Without a path the file is only named. */
- (void)add:(NSUInteger)at file:(NSString *)name path:(NSString *)path kind:(NSString *)mime size:(double)size flags:(NSString *)flags {
    if (![clean(path) isEqual:path] || ![clean(name) isEqual:name]) return;
    files[@(at)] = [NSString stringWithFormat:@"%@\x1f%@\x1f%@\x1f%@\x1f\x1f%@", name, path, clean(mime ?: @""), size >= 0 ? [NSString stringWithFormat:@"%.0f", size] : @"", flags];
}
- (void)add:(NSUInteger)at url:(NSURL *)file kind:(NSString *)mime most:(double)most flags:(NSString *)flags {
    NSDictionary *about = [NSFileManager.defaultManager attributesOfItemAtPath:file.path error:NULL];
    double size = about && ![about.fileType isEqual:NSFileTypeDirectory] ? (double)about.fileSize : -1;
    BOOL large = most > 0 && size > most;
    [self add:at file:file.lastPathComponent path:large ? @"" : file.path kind:mime size:size flags:large ? [flags stringByAppendingString:@"b"] : flags];
}
- (void)addLink:(NSURL *)u {
    NSString *s = u.absoluteString, *way = u.scheme.lowercaseString;
    if (([way isEqual:@"http"] || [way isEqual:@"https"]) && ![links containsObject:clean(s)]) [links addObject:clean(s)];
}
- (void)addKind:(NSString *)mime { if (![kinds containsObject:mime]) [kinds addObject:mime]; }
- (NSString *)said {
    NSMutableArray *parts = [NSMutableArray array];
    for (NSNumber *n in [files.allKeys sortedArrayUsingSelector:@selector(compare:)]) [parts addObject:[@"f" stringByAppendingString:files[n]]];
    for (NSString *l in links) [parts addObject:[@"l" stringByAppendingString:l]];
    if (text.length) [parts addObject:[@"t" stringByAppendingString:clean(text)]];
    if (html.length) [parts addObject:[@"h" stringByAppendingString:clean(html)]];
    for (NSString *k in kinds) [parts addObject:[@"k" stringByAppendingString:k]];
    return parts.count ? [parts componentsJoinedByString:@"\x1e"] : nil;
}
@end

/* ---- what a thing is ---- */

static BOOL is_a(NSString *type, UTType *what) { return [[UTType typeWithIdentifier:type] conformsToType:what]; }
static NSString *mime_of(NSString *type) { return [UTType typeWithIdentifier:type].preferredMIMEType ?: @"application/octet-stream"; }

/* The type under which it is a file: anything that is neither a text nor a link, and a text as well if it has the name of
 * one. A picture is handed on in a kind that most can read, if it is there in one. nil if it is none. */
static NSString *file_type(NSArray<NSString *> *types, BOOL named) {
    for (NSString *t in types) if (is_a(t, UTTypeURL) || (!named && is_a(t, UTTypeText))) return nil;
    for (UTType *known in @[UTTypePNG, UTTypeJPEG, UTTypeGIF, UTTypeWebP]) if ([types containsObject:known.identifier]) return known.identifier;
    for (NSString *t in types) if (is_a(t, UTTypeData) || is_a(t, UTTypeFolder)) return t;
    return nil;
}

static NSString *file_name(NSString *suggested, NSString *type) {
    NSString *ending = [UTType typeWithIdentifier:type].preferredFilenameExtension, *name = suggested.length ? suggested : is_a(type, UTTypeImage) ? @"image" : @"file";
    return name.pathExtension.length || !ending.length ? name : [name stringByAppendingPathExtension:ending];
}

/* ---- pasting ---- */

static NSURL *written(NSData *d, NSString *name) {
    NSURL *here = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
    return [d writeToURL:here atomically:NO] ? sys_keep(here, name, YES) : nil;
}

/* What was copied in Files lies on the clipboard as data, and what an app on a Mac copied as the place of a file. */
NSString *bn_goods_on(UIPasteboard *board, double most) {
    BNGoods *g = [BNGoods new];
    NSInteger n = board.numberOfItems;
    NSArray<NSArray<NSString *> *> *types = [board pasteboardTypesForItemSet:nil];
    NSArray<NSItemProvider *> *items = board.itemProviders;
    BOOL text_is_file = NO;
    for (NSInteger i = 0; i < n && i < (NSInteger)types.count; i++) {
        NSIndexSet *only = [NSIndexSet indexSetWithIndex:(NSUInteger)i];
        NSString *name = i < (NSInteger)items.count ? items[(NSUInteger)i].suggestedName : nil, *type = file_type(types[(NSUInteger)i], name.length > 0);
        if ([types[(NSUInteger)i] containsObject:UTTypeFileURL.identifier]) {
            NSData *d = [board dataForPasteboardType:UTTypeFileURL.identifier inItemSet:only].firstObject;
            NSURL *u = d.length ? [NSURL URLWithDataRepresentation:d relativeToURL:nil] : nil;
            if (u.isFileURL && [NSFileManager.defaultManager isReadableFileAtPath:u.path]) { [g add:(NSUInteger)i url:u kind:nil most:most flags:@""]; continue; }
        }
        if (!type) continue;
        NSData *d = [board dataForPasteboardType:type inItemSet:only].firstObject;
        if (!d) continue;
        if (is_a(type, UTTypeText)) text_is_file = YES;
        name = file_name(name, type);
        if (most > 0 && d.length > most) { [g add:(NSUInteger)i file:name path:@"" kind:mime_of(type) size:(double)d.length flags:@"tb"]; continue; }
        NSURL *kept = written(d, name);
        if (kept) [g add:(NSUInteger)i url:kept kind:mime_of(type) most:0 flags:@"t"];
    }
    /* One that is there only as an object of UIKit's. */
    if (!g->files.count && board.hasImages) {
        NSData *png = UIImagePNGRepresentation(board.image);
        BOOL large = most > 0 && png.length > most;
        NSURL *kept = png && !large ? written(png, @"image.png") : nil;
        if (kept) [g add:0 url:kept kind:@"image/png" most:0 flags:@"t"];
        else if (large) [g add:0 file:@"image.png" path:@"" kind:@"image/png" size:(double)png.length flags:@"tb"];
    }
    if (!text_is_file) { g->text = board.string; g->html = sys_page_on_board(); }
    if (board.hasURLs) for (NSURL *u in board.URLs) [g addLink:u];
    return [g said];
}

/* ---- drops ---- */

static __weak BNView *drop_on; /* the node that something is dragged over */
static BOOL may_drop;          /* what the app says of it there */
static CGPoint offered_at;

static void drag_over(BNView *v) {
    BNView *was = drop_on;
    if (was == v) return;
    if (was) bn_say(was, (BnEvent){.kind = BN_EV_DRAG_OVER});
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_DRAG_OVER, .a = 1});
    drop_on = v;
    offered_at = CGPointMake(NAN, NAN);
    may_drop = YES;
}

void bn_take_drop(BOOL yes) { may_drop = yes; }
void bn_goods_forget(BNView *v) { if (drop_on == v) drop_on = nil; }

static BNView *drop_target(CGPoint p) {
    BNView *v = bn_usable(bn_hit(p));
    while (v && !(v->wants & BN_WANTS_DROP)) v = bn_parent(v);
    return v;
}

/* While something is only dragged iOS tells its kinds and names. */
static NSString *offered(id<UIDropSession> s) {
    BNGoods *g = [BNGoods new];
    NSUInteger i = 0;
    for (UIDragItem *item in s.items) {
        NSItemProvider *p = item.itemProvider;
        NSArray<NSString *> *types = p.registeredTypeIdentifiers;
        NSString *type = file_type(types, p.suggestedName.length > 0);
        if (type) { [g add:i++ file:p.suggestedName ? file_name(p.suggestedName, type) : @"" path:@"" kind:mime_of(type) size:-1 flags:@""]; continue; }
        for (NSString *t in types) [g addKind:is_a(t, UTTypeURL) ? @"text/uri-list" : is_a(t, UTTypeHTML) ? @"text/html" : is_a(t, UTTypeText) ? @"text/plain" : mime_of(t)];
    }
    return [g said] ?: @"";
}

static void drop(BNView *v, id<UIDropSession> s) {
    CGPoint p = [v convertPoint:[s locationInView:bn_stage] fromView:bn_stage];
    __weak BNView *to = v;
    dispatch_group_t all = dispatch_group_create();
    BNGoods *g = [BNGoods new];
    NSMutableArray<NSString *> *texts = [NSMutableArray array];
    NSUInteger i = 0;
    for (UIDragItem *item in s.items) {
        NSUInteger at = i++;
        NSItemProvider *from = item.itemProvider;
        NSString *type = file_type(from.registeredTypeIdentifiers, from.suggestedName.length > 0), *suggested = from.suggestedName;
        void (^done)(void (^)(void)) = ^(void (^take)(void)) { dispatch_async(dispatch_get_main_queue(), ^{ take(); dispatch_group_leave(all); }); };
        dispatch_group_enter(all);
        if (type) {
            [from loadFileRepresentationForTypeIdentifier:type completionHandler:^(NSURL *file, NSError *e) {
                (void)e;
                /* It is gone when this returns. */
                NSURL *kept = file ? sys_keep(file, file_name(suggested.length ? suggested : file.lastPathComponent, type), NO) : nil;
                done(^{ if (kept) [g add:at url:kept kind:mime_of(type) most:0 flags:@"t"]; });
            }];
        } else if ([from canLoadObjectOfClass:[NSURL class]]) {
            [from loadObjectOfClass:[NSURL class] completionHandler:^(id u, NSError *e) { (void)e; done(^{ if (u) [g addLink:u]; }); }];
        } else {
            [from loadObjectOfClass:[NSString class] completionHandler:^(id t, NSError *e) { (void)e; done(^{ if ([t length]) [texts addObject:t]; }); }];
            if ([from.registeredTypeIdentifiers containsObject:UTTypeHTML.identifier]) {
                dispatch_group_enter(all);
                [from loadDataRepresentationForTypeIdentifier:UTTypeHTML.identifier completionHandler:^(NSData *d, NSError *e) {
                    (void)e;
                    NSString *page = d ? [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] : nil;
                    done(^{ if (page) g->html = page; });
                }];
            }
        }
    }
    dispatch_group_notify(all, dispatch_get_main_queue(), ^{
        g->text = [texts componentsJoinedByString:@"\n"];
        NSString *said = [g said];
        if (said) bn_say(to, (BnEvent){.kind = BN_EV_DROP, .a = p.x, .b = p.y, .text = said.UTF8String});
    });
}

/* ---- dragging out ---- */

void bn_set_carry(BNView *v, BnIn *in) {
    NSMutableArray<NSString *> *all = [NSMutableArray array];
    for (uint16_t n = bn_u16(in); n > 0 && !in->bad; n--) { BnStr path = bn_str(in); if (!in->bad) [all addObject:bn_string(path)]; }
    NSString *text = bn_string(bn_str(in));
    if (in->bad) return;
    v->carried = all.count || text.length ? all : nil;
    v->carried_text = text;
}

static __weak BNView *packed; /* is on its way */

@implementation BNStage (Goods)

- (BOOL)dropInteraction:(UIDropInteraction *)i canHandleSession:(id<UIDropSession>)s {
    (void)i;
    return [s hasItemsConformingToTypeIdentifiers:@[UTTypeData.identifier, UTTypeFolder.identifier]] || [s canLoadObjectsOfClass:[NSString class]] || [s canLoadObjectsOfClass:[NSURL class]];
}
- (UIDropProposal *)dropInteraction:(UIDropInteraction *)i sessionDidUpdate:(id<UIDropSession>)s {
    (void)i;
    CGPoint p = [s locationInView:self];
    BNView *v = drop_target(p);
    drag_over(v);
    CGPoint at = v ? [v convertPoint:p fromView:self] : CGPointZero;
    if (v && !CGPointEqualToPoint(at, offered_at)) {
        offered_at = at;
        bn_say(v, (BnEvent){.kind = BN_EV_OFFER, .a = at.x, .b = at.y, .text = offered(s).UTF8String});
    }
    return [[UIDropProposal alloc] initWithDropOperation:v && may_drop ? UIDropOperationCopy : UIDropOperationCancel];
}
- (void)dropInteraction:(UIDropInteraction *)i sessionDidExit:(id<UIDropSession>)s { (void)i, (void)s; drag_over(nil); }
- (void)dropInteraction:(UIDropInteraction *)i sessionDidEnd:(id<UIDropSession>)s { (void)i, (void)s; drag_over(nil); }
- (void)dropInteraction:(UIDropInteraction *)i performDrop:(id<UIDropSession>)s {
    (void)i;
    BNView *v = drop_target([s locationInView:self]);
    drag_over(nil);
    if (v) drop(v, s);
}

/* A view that carries something is lifted by holding it, as everywhere on iOS. */
- (NSArray<UIDragItem *> *)dragInteraction:(UIDragInteraction *)i itemsForBeginningSession:(id<UIDragSession>)s {
    (void)i;
    BNView *v = bn_usable(bn_hit([s locationInView:self]));
    while (v && !v->carried) v = bn_parent(v);
    if (!v) return @[];
    NSMutableArray<UIDragItem *> *all = [NSMutableArray array];
    for (NSString *path in v->carried) {
        NSItemProvider *p = path.isAbsolutePath ? [[NSItemProvider alloc] initWithContentsOfURL:[NSURL fileURLWithPath:path]] : nil;
        if (p) [all addObject:[[UIDragItem alloc] initWithItemProvider:p]];
    }
    if (v->carried_text.length) [all addObject:[[UIDragItem alloc] initWithItemProvider:[[NSItemProvider alloc] initWithObject:v->carried_text]]];
    packed = all.count ? v : nil;
    return all;
}
- (UITargetedDragPreview *)dragInteraction:(UIDragInteraction *)i previewForLiftingItem:(UIDragItem *)item session:(id<UIDragSession>)s {
    (void)i, (void)item, (void)s;
    BNView *v = packed;
    return v.window ? [[UITargetedDragPreview alloc] initWithView:v] : nil;
}
/* What else the finger was about to do ends here. */
- (void)dragInteraction:(UIDragInteraction *)i sessionWillBegin:(id<UIDragSession>)s { (void)i, (void)s; bn_let_go(); }
- (void)dragInteraction:(UIDragInteraction *)i session:(id<UIDragSession>)s didEndWithOperation:(UIDropOperation)how {
    (void)i, (void)s;
    BNView *v = packed;
    packed = nil;
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_CARRIED, .a = how == UIDropOperationCopy || how == UIDropOperationMove});
}
@end
