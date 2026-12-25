// Ported from nsh crates/nsh-platform-macos/src/{file_drop,system}.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* What comes into the window from elsewhere, dropped or pasted, and what is dragged out of it. A picture that another
 * program offers only as data, and a file that it only promises, go into a folder of their own in the system's
 * temporary one, which the system empties by itself: the app may read them long after the drop. */
#import "appkit_host.h"
#include <math.h>
#include <unistd.h>

/* Pictures as other programs offer them, the best first, and what the web calls them. */
static NSString *const pictures[][3] = {
#ifdef GNUSTEP
    {@"NSPasteboardTypePNG", @"image/png", @"png"}, {@"NSTIFFPboardType", @"image/tiff", @"tiff"},
#else
    {@"public.png", @"image/png", @"png"}, {@"public.jpeg", @"image/jpeg", @"jpg"}, {@"com.compuserve.gif", @"image/gif", @"gif"}, {@"org.webmproject.webp", @"image/webp", @"webp"},
    {@"com.microsoft.bmp", @"image/bmp", @"bmp"}, {@"public.tiff", @"image/tiff", @"tiff"},
#endif
};
enum { PICTURES = sizeof pictures / sizeof *pictures, KIND = 0, MIME = 1, ENDING = 2 };

/* These two keep the parts of a text apart: see BN_EV_DROP. */
static NSString *clean(NSString *s) {
    if ([s rangeOfString:@"\x1e"].location == NSNotFound && [s rangeOfString:@"\x1f"].location == NSNotFound) return s;
    return [[s stringByReplacingOccurrencesOfString:@"\x1e" withString:@""] stringByReplacingOccurrencesOfString:@"\x1f" withString:@""];
}

@interface BNGoods : NSObject {
@public
    NSMutableArray<NSString *> *files, *links, *kinds;
    NSString *text, *html;
}
@end
@implementation BNGoods
- (instancetype)init {
    if ((self = [super init])) { files = [NSMutableArray array]; links = [NSMutableArray array]; kinds = [NSMutableArray array]; }
    return self;
}
- (void)addFile:(NSString *)name path:(NSString *)path mime:(NSString *)mime size:(double)size flags:(NSString *)flags {
    if (![clean(path) isEqual:path] || ![clean(name) isEqual:name]) return;
    [files addObject:[NSString stringWithFormat:@"%@\x1f%@\x1f%@\x1f%@\x1f\x1f%@", name, path, mime, size >= 0 ? [NSString stringWithFormat:@"%.0f", size] : @"", flags]];
}
/* One that is on this computer. With a limit larger ones are only named. */
- (void)addPath:(NSString *)path most:(double)most flags:(NSString *)flags {
    NSDictionary *about = [NSFileManager.defaultManager attributesOfItemAtPath:path error:NULL];
    double size = [about.fileType isEqual:NSFileTypeRegular] ? (double)about.fileSize : -1;
    BOOL large = most > 0 && size > most;
    [self addFile:path.lastPathComponent path:large ? @"" : path mime:@"" size:size flags:large ? [flags stringByAppendingString:@"b"] : flags];
}
- (void)addLink:(NSString *)s {
    NSString *way = [NSURL URLWithString:s].scheme.lowercaseString;
    if (([way isEqual:@"http"] || [way isEqual:@"https"]) && ![links containsObject:s]) [links addObject:clean(s)];
}
- (void)addKind:(NSString *)mime { if (![kinds containsObject:mime]) [kinds addObject:mime]; }
- (NSString *)said {
    NSMutableArray *parts = [NSMutableArray array];
    for (NSString *f in files) [parts addObject:[@"f" stringByAppendingString:f]];
    for (NSString *l in links) [parts addObject:[@"l" stringByAppendingString:l]];
    if (text.length) [parts addObject:[@"t" stringByAppendingString:clean(text)]];
    if (html.length) [parts addObject:[@"h" stringByAppendingString:clean(html)]];
    for (NSString *k in kinds) [parts addObject:[@"k" stringByAppendingString:k]];
    return parts.count ? [parts componentsJoinedByString:@"\x1e"] : nil;
}
@end

/* ---- what a clipboard or a drag holds ---- */

/* A folder that nobody else has, for what this makes. */
static NSString *new_folder(void) {
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[@"blood-native-" stringByAppendingString:NSProcessInfo.processInfo.globallyUniqueString]];
    return [NSFileManager.defaultManager createDirectoryAtPath:path withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions: @0700} error:NULL] ? path : nil;
}

static NSData *as_png(NSData *data) {
    NSBitmapImageRep *r = [NSBitmapImageRep imageRepWithData:data];
    return [r representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}

/* `name` is that of a file that it is a picture of, or nil. */
static void add_picture(BNGoods *g, NSData *data, int which, NSString *name, double most) {
    if (most > 0 && data.length > most) { [g addFile:name ?: @"" path:@"" mime:pictures[which][MIME] size:(double)data.length flags:@"b"]; return; }
    NSString *ending = pictures[which][ENDING];
    /* Few programs read these two. */
    if ([ending isEqual:@"tiff"] || [ending isEqual:@"bmp"]) { NSData *png = as_png(data); if (png) { data = png; ending = @"png"; } }
    NSString *path = [new_folder() stringByAppendingPathComponent:[name.stringByDeletingPathExtension.length ? name.stringByDeletingPathExtension : @"image" stringByAppendingPathExtension:ending]];
    if (path && [data writeToFile:path atomically:NO]) [g addPath:path most:0 flags:@"t"];
}

/* The first kind of picture there is from `i` on, or -1. */
static int picture_in(NSArray *types, int i) {
    for (; i < PICTURES; i++) if ([types containsObject:pictures[i][KIND]]) return i;
    return -1;
}

#ifndef GNUSTEP
/* The kinds that promised files most often have. */
static NSString *mime_of(NSString *type) {
    for (int i = 0; i < PICTURES; i++) if ([pictures[i][KIND] isEqual:type]) return pictures[i][MIME];
    if ([type isEqual:@"com.adobe.pdf"]) return @"application/pdf";
    if ([type isEqual:@"public.plain-text"] || [type isEqual:@"public.utf8-plain-text"]) return @"text/plain";
    if ([type hasPrefix:@"public.mpeg-4"]) return @"video/mp4";
    return @"application/octet-stream";
}
#endif

/* What a picture is that a program offers so, once it is in a file. */
static NSString *mime_as_given(int which) { return which == PICTURES - 1 || [pictures[which][ENDING] isEqual:@"bmp"] ? @"image/png" : pictures[which][MIME]; }

enum { LONG = 10000 };

/* All that is in it. While it is only dragged (`offer`) nothing is written, and pictures and promised files have no path. What
 * was promised comes later, by `promises`. */
static BNGoods *read_board(NSPasteboard *board, double most, BOOL offer, NSArray *__strong *promises) {
    BNGoods *g = [BNGoods new];
#ifdef GNUSTEP
    (void)promises;
    for (NSString *path in [board propertyListForType:NSFilenamesPboardType]) [g addPath:path most:most flags:@""];
    int which = g->files.count ? -1 : picture_in(board.types, 0);
    if (which >= 0 && offer) [g addFile:@"" path:@"" mime:mime_as_given(which) size:-1 flags:@""];
    else if (which >= 0) add_picture(g, [board dataForType:pictures[which][KIND]], which, nil, most);
    if ([board.types containsObject:NSURLPboardType]) [g addLink:[NSURL URLFromPasteboard:board].absoluteString];
#else
    NSArray *promised = promises ? [board readObjectsForClasses:@[[NSFilePromiseReceiver class]] options:nil] : nil;
    for (NSPasteboardItem *i in board.pasteboardItems) {
        NSString *url = [i stringForType:NSPasteboardTypeFileURL];
        NSString *path = url ? [NSURL URLWithString:url].filePathURL.path : nil;
        int which = picture_in(i.types, 0);
        /* The Finder adds the file's icon. Others may name a file of their own that nobody else can read. */
        BOOL ours = path && (which < 0 || [i.types containsObject:@"com.apple.finder.node"] || [i.types containsObject:@"com.apple.finder.noderef"] || access(path.fileSystemRepresentation, R_OK) == 0);
        if (ours) { [g addPath:path most:most flags:@""]; continue; }
        if (which >= 0 && !promised.count) {
            if (offer) [g addFile:path.lastPathComponent ?: @"" path:@"" mime:mime_as_given(which) size:-1 flags:@""];
            else {
                /* A program may offer a kind that it then has nothing of. */
                NSData *data = nil;
                for (; which >= 0 && !data.length; which = data.length ? which : picture_in(i.types, which + 1)) data = [i dataForType:pictures[which][KIND]];
                if (data.length) add_picture(g, data, which, path.lastPathComponent, most);
            }
        } else if (path && !promised.count) [g addPath:path most:most flags:@""];
        NSString *link = [i stringForType:NSPasteboardTypeURL];
        if (link) [g addLink:link];
    }
    /* A file that is there needs no promise. */
    if (g->files.count) promised = nil;
    for (NSFilePromiseReceiver *r in promised) for (NSString *type in r.fileTypes) if (offer) [g addFile:@"" path:@"" mime:mime_of(type) size:-1 flags:@""];
    if (promises) *promises = promised.count ? promised : nil;
#endif
    g->text = [board stringForType:NSPasteboardTypeString];
    g->html = [board stringForType:NSPasteboardTypeHTML];
    if (offer) {
        /* It is told again with every movement. What is long is only named, and all of it comes with the drop. */
        BOOL has_text = g->text.length > 0, has_html = g->html.length > 0;
        if (g->text.length > LONG) g->text = nil;
        if (g->html.length > LONG) g->html = nil;
        if (has_text) [g addKind:@"text/plain"];
        if (has_html) [g addKind:@"text/html"];
        if (g->links.count) [g addKind:@"text/uri-list"];
    }
    return g;
}

NSString *bn_goods_in(NSPasteboard *board, double most) {
    @try { return [read_board(board, most, NO, NULL) said]; }
    @catch (NSException *e) { NSLog(@"Nothing was pasted: %@", e.reason); return nil; }
}

/* ---- drops ---- */

static __weak BNView *drop_on; /* the node that something is dragged over */
static BOOL may_drop;          /* what the app says of it there */
static NSPoint offered_at;
static NSString *offered;      /* what is dragged: reading it takes a while */
static NSInteger offered_as;

NSArray *bn_drag_types(void) {
    NSMutableArray *all = [NSMutableArray arrayWithObjects:NSPasteboardTypeString, NSPasteboardTypeHTML, nil];
    for (int i = 0; i < PICTURES; i++) [all addObject:pictures[i][KIND]];
#ifdef GNUSTEP
    [all addObjectsFromArray:@[NSFilenamesPboardType, NSURLPboardType]];
#else
    [all addObjectsFromArray:@[NSPasteboardTypeFileURL, NSPasteboardTypeURL]];
    [all addObjectsFromArray:NSFilePromiseReceiver.readableDraggedTypes];
#endif
    return all;
}

static void drag_over(BNView *v) {
    BNView *was = drop_on;
    if (was == v) return;
    if (was) bn_say(was, (BnEvent){.kind = BN_EV_DRAG_OVER});
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_DRAG_OVER, .a = 1});
    drop_on = v;
    offered_at = NSMakePoint(NAN, NAN);
    may_drop = YES;
}

void bn_take_drop(BOOL yes) { may_drop = yes; }

void bn_goods_forget(BNView *v) { if (drop_on == v) drop_on = nil; }

static BNView *drop_target(id<NSDraggingInfo> info) {
    BNView *v = bn_usable(bn_hit(info.draggingLocation));
    while (v && !(v->wants & BN_WANTS_DROP)) v = bn_parent(v);
    return v;
}

/* A copy, or what stands for no operation of its own. Never a move, which would take away what was dragged, or a link. */
static NSDragOperation operation(id<NSDraggingInfo> info) {
    NSDragOperation all = info.draggingSourceOperationMask;
    return all & NSDragOperationCopy ? NSDragOperationCopy : all & NSDragOperationGeneric ? NSDragOperationGeneric : NSDragOperationNone;
}

NSDragOperation bn_drag(id<NSDraggingInfo> info, BOOL over) {
    NSDragOperation how = over ? operation(info) : NSDragOperationNone;
    BNView *v = how ? drop_target(info) : nil;
    drag_over(v);
    if (!v) return NSDragOperationNone;
    NSPasteboard *board = info.draggingPasteboard;
    if (!offered || offered_as != board.changeCount) {
        NSArray *promises = nil;
        offered = [read_board(board, 0, YES, &promises) said] ?: @"";
        offered_as = board.changeCount;
    }
    NSPoint at = bn_local(v, info.draggingLocation);
    if (!NSEqualPoints(at, offered_at)) {
        offered_at = at;
        bn_say(v, (BnEvent){.kind = BN_EV_OFFER, .a = at.x, .b = at.y, .text = offered});
    }
    return may_drop ? how : NSDragOperationNone;
}

#ifndef GNUSTEP
/* The other program writes the files that it promised, one after the other and maybe not all of them. */
static void take_promises(BNView *v, NSPoint at, BNGoods *g, NSArray<NSFilePromiseReceiver *> *promises) {
    static NSOperationQueue *queue;
    if (!queue) queue = [NSOperationQueue new];
    NSString *folder = new_folder();
    __block NSUInteger left = 0;
    for (NSFilePromiseReceiver *r in promises) left += MAX(r.fileTypes.count, 1u);
    if (!folder) return;
    for (NSFilePromiseReceiver *r in promises) {
        [r receivePromisedFilesAtDestination:[NSURL fileURLWithPath:folder isDirectory:YES] options:@{} operationQueue:queue reader:^(NSURL *file, NSError *error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!error && file.path) [g addPath:file.path most:0 flags:@"t"];
                if (--left) return;
                NSString *all = [g said];
                if (all) bn_say(v, (BnEvent){.kind = BN_EV_DROP, .a = at.x, .b = at.y, .text = all});
            });
        }];
    }
}
#endif

BOOL bn_drop(id<NSDraggingInfo> info) {
    BNView *v = operation(info) ? drop_target(info) : nil;
    BOOL yes = v && (v != drop_on || may_drop);
    NSPoint at = v ? bn_local(v, info.draggingLocation) : NSZeroPoint;
    drag_over(nil);
    offered = nil;
    if (!yes) return NO;
    NSArray *promises = nil;
    BNGoods *g = read_board(info.draggingPasteboard, 0, NO, &promises);
#ifndef GNUSTEP
    if (promises) { take_promises(v, at, g, promises); return YES; }
#endif
    NSString *all = [g said];
    if (!all) return NO;
    bn_say(v, (BnEvent){.kind = BN_EV_DROP, .a = at.x, .b = at.y, .text = all});
    return YES;
}

/* ---- dragging out ---- */

#ifndef GNUSTEP
static __weak BNView *packed;

@interface BNStage (Carries) <NSDraggingSource>
@end
@implementation BNStage (Carries)
- (NSDragOperation)draggingSession:(NSDraggingSession *)s sourceOperationMaskForDraggingContext:(NSDraggingContext)c { (void)s, (void)c; return NSDragOperationCopy; }
- (void)draggingSession:(NSDraggingSession *)s endedAtPoint:(NSPoint)p operation:(NSDragOperation)how {
    (void)s, (void)p;
    BNView *v = packed;
    packed = nil;
    if (v) bn_say(v, (BnEvent){.kind = BN_EV_CARRIED, .a = how != NSDragOperationNone});
}
@end

BOOL bn_carry(BNView *v, NSEvent *e) {
    NSMutableArray *items = [NSMutableArray array];
    NSRect at = [v convertRect:v.bounds toView:bn_stage];
    /* The view as it looks now. */
    NSBitmapImageRep *r = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    NSImage *picture = [[NSImage alloc] initWithSize:v.bounds.size];
    if (r) { [v cacheDisplayInRect:v.bounds toBitmapImageRep:r]; [picture addRepresentation:r]; }
    NSMutableArray *things = [NSMutableArray array];
    for (NSString *f in v->carried) [things addObject:[NSURL fileURLWithPath:f]];
    if (v->carried_text.length) [things addObject:v->carried_text];
    for (id thing in things) {
        NSDraggingItem *i = [[NSDraggingItem alloc] initWithPasteboardWriter:thing];
        [i setDraggingFrame:at contents:items.count ? nil : picture];
        [items addObject:i];
    }
    if (!items.count) return NO;
    packed = v;
    return [bn_stage beginDraggingSessionWithItems:items event:e source:(BNStage *)bn_stage] != nil;
}
#else
/* GNUstep has no sessions to drag with. */
BOOL bn_carry(BNView *v, NSEvent *e) { (void)v, (void)e; return NO; }
#endif
