/* The services of iOS that the host asks for, as far as a check needs them. */
#import "imitation.h"
#include <cairo.h>
#include <objc/runtime.h>
#define LOG(...) [fake_log addObject:[NSString stringWithFormat:__VA_ARGS__]]
int fake_picks = 1;
BOOL fake_no_paste, fake_no_push;
NSString *fake_language = @"en";
NSDictionary *fake_plist, *fake_launch;

/* ---- kinds ---- */
@implementation UTType {
    NSString *_id;
}
+ (UTType *)make:(NSString *)s {
    UTType *t = [self new];
    t->_id = s;
    return t;
}
+ (instancetype)typeWithIdentifier:(NSString *)s {
    return s.length ? [self make:s] : nil;
}
+ (instancetype)typeWithFilenameExtension:(NSString *)e {
    NSDictionary *d = @{@"txt" : @"public.plain-text", @"md" : @"net.daringfireball.markdown", @"png" : @"public.png"};
    return [self make:d[e] ?: [@"dyn." stringByAppendingString:e]];
}
+ (instancetype)typeWithMIMEType:(NSString *)m {
    NSDictionary *d = @{@"image/png" : @"public.png", @"text/html" : @"public.html", @"application/pdf" : @"com.adobe.pdf"};
    return [self make:d[m] ?: [@"dyn." stringByAppendingString:m]];
}
- (NSString *)identifier {
    return _id;
}
- (NSString *)preferredMIMEType {
    return nil;
}
- (NSString *)preferredFilenameExtension {
    return nil;
}
- (BOOL)isDynamic {
    return [_id hasPrefix:@"dyn."];
}
- (BOOL)conformsToType:(UTType *)t {
    NSDictionary *up = @{
        @"public.png" : @"public.image",
        @"public.jpeg" : @"public.image",
        @"public.heic" : @"public.image",
        @"public.image" : @"public.data",
        @"com.adobe.pdf" : @"public.data",
        @"public.plain-text" : @"public.text",
        @"public.utf8-plain-text" : @"public.plain-text",
        @"public.html" : @"public.text",
        @"public.text" : @"public.data",
        @"public.url" : @"public.data"
    };
    for (NSString *s = _id; s; s = up[s])
        if ([s isEqual:t.identifier]) return YES;
    return NO;
}
@end

UTType *UTTypeData, *UTTypeImage, *UTTypeFolder, *UTTypeText, *UTTypeUTF8PlainText, *UTTypeURL, *UTTypeHTML, *UTTypeRTF, *UTTypeFlatRTFD, *UTTypeWebArchive, *UTTypePNG,
    *UTTypeJPEG, *UTTypeGIF, *UTTypeWebP;
__attribute__((constructor)) static void kinds(void) {
    @autoreleasepool {
#define K(n, s) n = [UTType make:s];
        K(UTTypeData, @"public.data")
        K(UTTypeImage, @"public.image") K(UTTypeFolder, @"public.folder") K(UTTypeText, @"public.text") K(UTTypeUTF8PlainText, @"public.utf8-plain-text")
            K(UTTypeURL, @"public.url") K(UTTypeHTML, @"public.html") K(UTTypeRTF, @"public.rtf") K(UTTypeFlatRTFD, @"com.apple.flat-rtfd")
                K(UTTypeWebArchive, @"com.apple.webarchive") K(UTTypePNG, @"public.png") K(UTTypeJPEG, @"public.jpeg") K(UTTypeGIF, @"com.compuserve.gif")
                    K(UTTypeWebP, @"org.webmproject.webp")
    }
}

/* ---- things to hand over ---- */
@implementation AppleItemProvider {
  @public
    NSData *_d;
    NSString *_ext;
    NSArray *_types;
}
- (instancetype)initWithContentsOfURL:(NSURL *)u {
    if (!(self = [super init])) return nil;
    _d = [NSData dataWithContentsOfFile:u.path];
    if (!_d) return nil;
    _ext = u.path.pathExtension;
    _types = @[ [UTType typeWithFilenameExtension:_ext].identifier ];
    return self;
}
+ (AppleItemProvider *)with:(NSString *)s as:(NSString *)type ext:(NSString *)e named:(NSString *)n {
    AppleItemProvider *p = [self new];
    p->_d = s ? [s dataUsingEncoding:NSUTF8StringEncoding] : nil;
    p->_types = @[ type ];
    p->_ext = e;
    p.suggestedName = n;
    return p;
}
- (NSArray *)registeredTypeIdentifiers {
    return _types;
}
- (NSProgress *)loadFileRepresentationForTypeIdentifier:(NSString *)t completionHandler:(void (^)(NSURL *, NSError *))h {
    (void)t;
    NSData *d = _d;
    NSString *e = _ext;
    dispatch_async(nil, ^{
        if (!d) {
            h(nil, nil);
            return;
        }
        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[@"given." stringByAppendingString:e]];
        [d writeToFile:path atomically:YES];
        h([NSURL fileURLWithPath:path], nil);
        [NSFileManager.defaultManager removeItemAtPath:path error:NULL];
    });
    return nil;
}
@end
@implementation UIPasteboard {
    NSArray *_items, *_providers;
    UIImage *_image;
}
+ (UIPasteboard *)generalPasteboard {
    static UIPasteboard *one;
    return one ?: (one = [self new]);
}
- (id)value:(NSString *)t {
    for (NSDictionary *i in _items)
        if (i[t]) return i[t];
    return nil;
}
- (NSString *)string {
    id s = fake_no_paste ? nil : [self value:@"public.utf8-plain-text"];
    return [s isKindOfClass:[NSData class]] ? [[NSString alloc] initWithData:s encoding:NSUTF8StringEncoding] : s;
}
- (void)setString:(NSString *)s {
    self.items = @[ @{@"public.utf8-plain-text" : s} ];
}
- (BOOL)hasStrings {
    return [self value:@"public.utf8-plain-text"] != nil;
}
- (BOOL)hasImages {
    return _image || [self value:@"public.png"] || [self value:@"public.jpeg"] || [self value:@"public.tiff"];
}
- (UIImage *)image {
    return fake_no_paste ? nil : _image;
}
- (void)setImage:(UIImage *)i {
    _items = nil;
    _image = i;
}
- (NSArray *)items {
    return _items;
}
- (void)setItems:(NSArray *)i {
    _items = [i copy];
    _providers = nil;
    _image = nil;
}
- (NSArray *)itemProviders {
    return _providers ?: @[];
}
- (void)setItemProviders:(NSArray *)p {
    _items = nil;
    _providers = [p copy];
}
- (BOOL)containsPasteboardTypes:(NSArray *)t {
    for (NSString *s in t)
        if ([self value:s]) return YES;
    return NO;
}
- (NSData *)dataForPasteboardType:(NSString *)t {
    return fake_no_paste ? nil : [self value:t];
}
- (void)setData:(NSData *)d forPasteboardType:(NSString *)t {
    self.items = @[ @{t : d} ];
}
@end
NSData *UIImagePNGRepresentation(UIImage *i) { return i ? [NSData dataWithBytes:"\x89PNG made" length:9] : nil; }

/* ---- activities, urls ---- */
NSString *const NSUserActivityTypeBrowsingWeb = @"NSUserActivityTypeBrowsingWeb";
@implementation AppleUserActivity {
    NSString *_t;
}
- (instancetype)initWithActivityType:(NSString *)t {
    if ((self = [super init])) _t = t;
    return self;
}
- (NSString *)activityType {
    return _t;
}
- (void)addUserInfoEntriesFromDictionary:(NSDictionary *)d {
    self.userInfo = d;
}
- (void)becomeCurrent {
    LOG(@"current %@ %@", _t, self.webpageURL ?: self.userInfo);
}
- (void)invalidate {
    LOG(@"invalid %@", _t);
}
@end
@implementation UIOpenURLContext {
  @public
    NSURL *_u;
}
- (NSURL *)URL {
    return _u;
}
@end
UIOpenURLContext *fake_url(NSString *s) {
    UIOpenURLContext *c = [UIOpenURLContext new];
    c->_u = [NSURL URLWithString:s];
    return c;
}
@implementation UISceneConnectionOptions {
  @public
    NSSet *_c, *_a;
}
- (NSSet *)URLContexts {
    return _c;
}
- (NSSet *)userActivities {
    return _a;
}
@end
void fake_scene_with(UISceneConnectionOptions *o, NSArray *u, NSArray *a) {
    o->_c = [NSSet setWithArray:u];
    o->_a = [NSSet setWithArray:a];
}
@implementation NSURL (Apple)
- (BOOL)startAccessingSecurityScopedResource {
    LOG(@"look into %@", self.lastPathComponent);
    return YES;
}
- (void)stopAccessingSecurityScopedResource {
}
@end
@implementation NSBundle (Apple)
- (NSArray *)preferredLocalizations {
    return @[ fake_language ];
}
- (NSString *)fake_id {
    return self == NSBundle.mainBundle ? @"org.example.services" : [self fake_id];
}
- (id)fake_info:(NSString *)k {
    return self == NSBundle.mainBundle && fake_plist[k] ? fake_plist[k] : [self fake_info:k];
}
@end
__attribute__((constructor)) static void bundle(void) {
    @autoreleasepool {
        method_exchangeImplementations(class_getInstanceMethod([NSBundle class], @selector(bundleIdentifier)), class_getInstanceMethod([NSBundle class], @selector(fake_id)));
        method_exchangeImplementations(class_getInstanceMethod([NSBundle class], @selector(objectForInfoDictionaryKey:)),
                                       class_getInstanceMethod([NSBundle class], @selector(fake_info:)));
    }
}

/* ---- over the app ---- */
UIViewController *fake_top(void) {
    UIViewController *c = fake_window.rootViewController;
    while (c.presentedViewController) c = c.presentedViewController;
    return c;
}
@interface UIAlertAction () {
  @public
    void (^_h)(UIAlertAction *);
    NSString *_t;
    UIAlertActionStyle _s;
}
@end
@implementation UIAlertAction
@synthesize enabled;
+ (instancetype)actionWithTitle:(NSString *)t style:(UIAlertActionStyle)s handler:(void (^)(UIAlertAction *))h {
    UIAlertAction *a = [self new];
    a->_t = t;
    a->_s = s;
    a->_h = [h copy];
    a.enabled = YES;
    return a;
}
- (NSString *)title {
    return _t;
}
- (UIAlertActionStyle)style {
    return _s;
}
@end
NSNotificationName const UITextFieldTextDidChangeNotification = @"typed";
@implementation UITextField (Services)
- (NSString *)placeholder {
    return self.attributedPlaceholder.string;
}
- (void)setPlaceholder:(NSString *)s {
    self.attributedPlaceholder = [[NSAttributedString alloc] initWithString:s ?: @""];
}
@end
@implementation UIAlertController {
    NSMutableArray *_a, *_f;
    UIAlertControllerStyle _s;
    NSString *_t, *_m;
}
@synthesize preferredAction;
+ (instancetype)alertControllerWithTitle:(NSString *)t message:(NSString *)m preferredStyle:(UIAlertControllerStyle)s {
    UIAlertController *c = [[self alloc] initWithNibName:nil bundle:nil];
    c->_a = [NSMutableArray array];
    c->_f = [NSMutableArray array];
    c->_s = s;
    c->_t = t;
    c->_m = m;
    return c;
}
- (void)addAction:(UIAlertAction *)a {
    [_a addObject:a];
}
- (NSArray *)actions {
    return _a;
}
- (void)addTextFieldWithConfigurationHandler:(void (^)(UITextField *))h {
    if (!_s) [NSException raise:@"UIKit" format:@"no fields in a sheet"];
    UITextField *f = [UITextField new];
    h(f);
    [_f addObject:f];
}
- (NSArray *)textFields {
    return _f;
}
- (UIAlertControllerStyle)preferredStyle {
    return _s;
}
@end
void fake_choose(NSString *t) {
    UIAlertController *a = (UIAlertController *)fake_top();
    for (UIAlertAction *x in a.actions)
        if ([x.title isEqual:t]) {
            if (!x.enabled) {
                LOG(@"cannot press %@", t);
                return;
            }
            [a dismissViewControllerAnimated:YES completion:nil];
            x->_h(x);
            return;
        }
    LOG(@"no button %@", t);
}
void fake_drop_top(void) {
    @autoreleasepool {
        [fake_top() dismissViewControllerAnimated:NO completion:nil];
    }
}
void fake_pull_down(void) {
    static UIViewController *kept;
    kept = fake_top();
    [kept dismissViewControllerAnimated:YES completion:nil];
    id<UIAdaptivePresentationControllerDelegate> d = kept.presentationController.delegate;
    if ([d respondsToSelector:@selector(presentationControllerDidDismiss:)]) [d presentationControllerDidDismiss:kept.presentationController];
}
@implementation UIActivityViewController {
  @public
    NSArray *_i;
}
@synthesize completionWithItemsHandler;
- (instancetype)initWithActivityItems:(NSArray *)i applicationActivities:(NSArray *)a {
    (void)a;
    if ((self = [super initWithNibName:nil bundle:nil])) _i = i;
    return self;
}
@end
@implementation UIDocumentPickerViewController {
  @public
    NSArray<UTType *> *_t;
    BOOL _copy;
}
@synthesize delegate, allowsMultipleSelection, directoryURL;
- (instancetype)initForOpeningContentTypes:(NSArray *)t asCopy:(BOOL)c {
    if ((self = [super initWithNibName:nil bundle:nil])) {
        _t = t;
        _copy = c;
    }
    return self;
}
@end
@implementation PHPickerFilter
+ (PHPickerFilter *)imagesFilter {
    return [self new];
}
- (id)copyWithZone:(NSZone *)z {
    (void)z;
    return self;
}
@end
@implementation PHPickerConfiguration
@end
@implementation PHPickerResult {
  @public
    AppleItemProvider *_p;
}
- (AppleItemProvider *)itemProvider {
    return _p;
}
@end
@implementation PHPickerViewController {
  @public
    PHPickerConfiguration *_c;
}
@synthesize delegate;
- (instancetype)initWithConfiguration:(PHPickerConfiguration *)c {
    if ((self = [super initWithNibName:nil bundle:nil])) _c = c;
    return self;
}
@end
void fake_answer(BOOL yes) {
    UIViewController *c = fake_top();
    if ([c isKindOfClass:[UIActivityViewController class]]) {
        UIActivityViewController *a = (id)c;
        id<UIActivityItemSource> first = a->_i.firstObject;
        LOG(@"share %lu: %@ about %@", (unsigned long)a->_i.count, [first activityViewController:a itemForActivityType:@"x"],
            [first activityViewController:a subjectForActivityType:@"x"]);
        void (^h)(UIActivityType, BOOL, NSArray *, NSError *) = a.completionWithItemsHandler;
        h(@"com.apple.UIKit.activity.Mail", NO, nil, nil); /* chosen and given up */
        [a dismissViewControllerAnimated:YES completion:nil];
        h(yes ? @"com.apple.UIKit.activity.Message" : nil, yes, nil, nil);
    } else if ([c isKindOfClass:[UIDocumentPickerViewController class]]) {
        UIDocumentPickerViewController *d = (id)c;
        LOG(@"documents %@ copy %d several %d in %@", [[d->_t valueForKey:@"identifier"] componentsJoinedByString:@" "], d->_copy, d.allowsMultipleSelection, d.directoryURL.path);
        id<UIDocumentPickerDelegate> to = d.delegate;
        if (!yes) [to documentPickerWasCancelled:d];
        else {
            NSMutableArray *u = [NSMutableArray array];
            for (int i = 0; i < fake_picks; i++) [u addObject:[NSURL fileURLWithPath:[NSString stringWithFormat:@"/inbox/%d.txt", i]]];
            [to documentPicker:d didPickDocumentsAtURLs:u];
        }
        [d dismissViewControllerAnimated:YES completion:nil];
    } else if ([c isKindOfClass:[PHPickerViewController class]]) {
        PHPickerViewController *p = (id)c;
        LOG(@"photos limit %ld mode %ld ordered %ld", (long)p->_c.selectionLimit, (long)p->_c.preferredAssetRepresentationMode, (long)p->_c.selection);
        NSMutableArray *all = [NSMutableArray array];
        /* A small one as it is, a large one on its side, one that cannot be read, and one that comes to nothing. */
        NSArray *files = @[ @"image public.png 40 30 1", @"image public.jpeg 4000 3000 6", @"image public.heic 100 50 1", @"no picture" ];
        for (int i = 0; yes && i < fake_picks; i++) {
            PHPickerResult *r = [PHPickerResult new];
            r->_p = i < 4 ? [AppleItemProvider with:files[(NSUInteger)i]
                                                 as:@"public.image"
                                                ext:@[ @"png", @"jpg", @"heic", @"bin" ][(NSUInteger)i]
                                              named:i == 2 ? nil : [NSString stringWithFormat:@"IMG_%d", i]]
                          : [AppleItemProvider with:nil as:@"public.image" ext:@"" named:nil];
            [all addObject:r];
        }
        [p.delegate picker:p didFinishPicking:all];
    }
}

/* ---- pictures: a line that says what they are ---- */
@interface BnCGImage : NSObject {
  @public
    cairo_surface_t *surface;
    int w, h;
}
@end
@interface FakeSource : NSObject {
  @public
    char type[40];
    int w, h, turned;
}
@end
@implementation FakeSource
@end
@interface FakeTarget : NSObject {
  @public
    char type[40], path[1024];
    int w, h;
    double q;
}
@end
@implementation FakeTarget
@end
#define SRC(s) ((__bridge FakeSource *)(void *)(s))
#define DST(s) ((__bridge FakeTarget *)(void *)(s))
#define KEY(n) const CFStringRef n = (__bridge CFStringRef) @ #n;
KEY(kCGImagePropertyPixelWidth)
KEY(kCGImagePropertyPixelHeight) KEY(kCGImagePropertyOrientation) KEY(kCGImageSourceCreateThumbnailFromImageAlways) KEY(kCGImageSourceCreateThumbnailWithTransform)
    KEY(kCGImageSourceThumbnailMaxPixelSize) KEY(kCGImageDestinationLossyCompressionQuality) CGImageSourceRef CGImageSourceCreateWithURL(CFURLRef u, CFDictionaryRef o) {
    (void)o;
    NSString *s = [NSString stringWithContentsOfFile:((__bridge NSURL *)u).path encoding:NSUTF8StringEncoding error:NULL];
    FakeSource *r = [FakeSource new];
    return s && sscanf(s.UTF8String, "image %39s %d %d %d", r->type, &r->w, &r->h, &r->turned) == 4 ? (CGImageSourceRef)(__bridge_retained void *)r : NULL;
}
size_t CGImageSourceGetPrimaryImageIndex(CGImageSourceRef s) {
    (void)s;
    return 0;
}
CFStringRef CGImageSourceGetType(CGImageSourceRef s) {
    static NSMutableArray *k;
    if (!k) k = [NSMutableArray array];
    NSString *t = @(SRC(s)->type);
    [k addObject:t];
    return (__bridge CFStringRef)t;
}
CFDictionaryRef CGImageSourceCopyPropertiesAtIndex(CGImageSourceRef s, size_t i, CFDictionaryRef o) {
    (void)i, (void)o;
    return (__bridge_retained CFDictionaryRef) @{
        (__bridge id)kCGImagePropertyPixelWidth : @(SRC(s)->w),
        (__bridge id)kCGImagePropertyPixelHeight : @(SRC(s)->h),
        (__bridge id)kCGImagePropertyOrientation : @(SRC(s)->turned)
    };
}
CGImageRef CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef s, size_t i, CFDictionaryRef o) {
    (void)i;
    NSDictionary *d = (__bridge NSDictionary *)o;
    double most = [d[(__bridge id)kCGImageSourceThumbnailMaxPixelSize] doubleValue], w = SRC(s)->turned >= 5 ? SRC(s)->h : SRC(s)->w,
           h = SRC(s)->turned >= 5 ? SRC(s)->w : SRC(s)->h, fit = MIN(1, most / MAX(w, h));
    BnCGImage *c = [NSClassFromString(@"BnCGImage") new];
    c->w = (int)(w * fit);
    c->h = (int)(h * fit);
    return (CGImageRef)(__bridge_retained void *)c;
}
CFArrayRef CGImageDestinationCopyTypeIdentifiers(void) { return (__bridge_retained CFArrayRef) @[ @"public.jpeg", @"public.png", @"public.heic" ]; }
CGImageDestinationRef CGImageDestinationCreateWithURL(CFURLRef u, CFStringRef t, size_t n, CFDictionaryRef o) {
    (void)n, (void)o;
    FakeTarget *d = [FakeTarget new];
    strcpy(d->type, ((__bridge NSString *)t).UTF8String);
    strcpy(d->path, ((__bridge NSURL *)u).path.UTF8String);
    return (CGImageDestinationRef)(__bridge_retained void *)d;
}
void CGImageDestinationAddImage(CGImageDestinationRef d, CGImageRef i, CFDictionaryRef p) {
    DST(d)->w = (int)CGImageGetWidth(i);
    DST(d)->h = (int)CGImageGetHeight(i);
    DST(d)->q = [((__bridge NSDictionary *)p)[(__bridge id)kCGImageDestinationLossyCompressionQuality] doubleValue];
}
bool CGImageDestinationFinalize(CGImageDestinationRef d) {
    return [[NSString stringWithFormat:@"image %s %d %d 1 quality %g", DST(d)->type, DST(d)->w, DST(d)->h, DST(d)->q] writeToFile:@(DST(d)->path)
                                                                                                                       atomically:YES
                                                                                                                         encoding:NSUTF8StringEncoding
                                                                                                                            error:NULL];
}

/* ---- notifications ---- */
NSErrorDomain const UNErrorDomain = @"UNErrorDomain";
NSString *const UNNotificationDefaultActionIdentifier = @"default", *const UNNotificationDismissActionIdentifier = @"dismiss";
@implementation UNNotificationSound {
  @public
    NSString *_n;
}
+ (instancetype)defaultSound {
    return [self new];
}
- (id)copyWithZone:(NSZone *)z {
    (void)z;
    return self;
}
+ (instancetype)soundNamed:(NSString *)n {
    UNNotificationSound *s = [self new];
    s->_n = n;
    return s;
}
@end
@implementation UNNotificationAttachment
+ (instancetype)attachmentWithIdentifier:(NSString *)i URL:(NSURL *)u options:(NSDictionary *)o error:(NSError **)e {
    (void)i, (void)u, (void)o, (void)e;
    return [self new];
}
@end
@implementation UNNotificationContent {
  @public
    NSDictionary *_i;
    NSString *_thread;
}
- (NSDictionary *)userInfo {
    return _i;
}
- (NSString *)threadIdentifier {
    return _thread ?: @"";
}
@end
@implementation UNMutableNotificationContent
@synthesize title, body, categoryIdentifier, sound, attachments;
- (void)setUserInfo:(NSDictionary *)i {
    _i = i;
}
- (NSDictionary *)userInfo {
    return _i;
}
@end
@implementation UNNotificationTrigger
@end
@implementation UNTimeIntervalNotificationTrigger {
  @public
    double _s;
}
+ (instancetype)triggerWithTimeInterval:(NSTimeInterval)s repeats:(BOOL)r {
    (void)r;
    if (s <= 0) [NSException raise:@"UN" format:@"no time"];
    UNTimeIntervalNotificationTrigger *t = [self new];
    t->_s = s;
    return t;
}
@end
@implementation UNNotificationRequest {
    NSString *_id;
    UNNotificationContent *_c;
  @public
    id _t;
}
+ (instancetype)requestWithIdentifier:(NSString *)i content:(UNNotificationContent *)c trigger:(id)t {
    UNNotificationRequest *r = [self new];
    r->_id = i;
    r->_c = c;
    r->_t = t;
    return r;
}
- (NSString *)identifier {
    return _id;
}
- (UNNotificationContent *)content {
    return _c;
}
@end
@implementation UNNotification {
  @public
    UNNotificationRequest *_r;
}
- (UNNotificationRequest *)request {
    return _r;
}
@end
@implementation UNNotificationResponse {
  @public
    UNNotification *_n;
    NSString *_a;
}
- (UNNotification *)notification {
    return _n;
}
- (NSString *)actionIdentifier {
    return _a;
}
@end
static UNAuthorizationStatus allowed;
@implementation UNNotificationSettings
- (UNAuthorizationStatus)authorizationStatus {
    return allowed;
}
@end
@implementation UNNotificationAction
+ (instancetype)actionWithIdentifier:(NSString *)i title:(NSString *)t options:(UNNotificationActionOptions)o {
    (void)i, (void)t, (void)o;
    return [self new];
}
@end
@implementation UNNotificationCategory {
    NSString *_n;
}
- (NSString *)identifier {
    return _n;
}
+ (instancetype)categoryWithIdentifier:(NSString *)i actions:(NSArray *)a intentIdentifiers:(NSArray *)n options:(UNNotificationCategoryOptions)o {
    (void)a, (void)n, (void)o;
    UNNotificationCategory *c = [self new];
    c->_n = i;
    return c;
}
@end
static NSSet *categories;
static NSMutableArray<UNNotification *> *delivered;
static NSMutableArray<UNNotificationRequest *> *pending;
@implementation UNUserNotificationCenter
@synthesize delegate;
+ (UNUserNotificationCenter *)currentNotificationCenter {
    static UNUserNotificationCenter *one;
    if (!one) {
        one = [self new];
        delivered = [NSMutableArray array];
        pending = [NSMutableArray array];
    }
    return one;
}
- (void)requestAuthorizationWithOptions:(UNAuthorizationOptions)o completionHandler:(void (^)(BOOL, NSError *))d {
    (void)o;
    allowed = UNAuthorizationStatusAuthorized;
    dispatch_async(nil, ^{ d(YES, nil); });
}
- (void)getNotificationCategoriesWithCompletionHandler:(void (^)(NSSet *))d {
    dispatch_async(nil, ^{ d(categories ?: [NSSet set]); });
}
- (void)setNotificationCategories:(NSSet *)c {
    categories = c;
    LOG(@"categories %lu", (unsigned long)c.count);
}
- (void)getNotificationSettingsWithCompletionHandler:(void (^)(UNNotificationSettings *))d {
    dispatch_async(nil, ^{ d([UNNotificationSettings new]); });
}
- (void)addNotificationRequest:(UNNotificationRequest *)r withCompletionHandler:(void (^)(NSError *))d {
    UNMutableNotificationContent *c = (id)r.content;
    if (!allowed) {
        d([NSError errorWithDomain:UNErrorDomain code:1 userInfo:nil]);
        return;
    }
    LOG(@"notify %@ %@ sound %@ after %g", r.identifier, c.title, c.sound ? c.sound->_n ?: @"usual" : @"none",
        r->_t ? round(((UNTimeIntervalNotificationTrigger *)r->_t)->_s * 10) / 10 : 0);
    if (r->_t) [pending addObject:r];
    else {
        UNNotification *n = [UNNotification new];
        n->_r = r;
        [delivered addObject:n];
    }
    d(nil);
}
- (void)getPendingNotificationRequestsWithCompletionHandler:(void (^)(NSArray *))d {
    d([pending copy]);
}
- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray *)i {
    for (UNNotificationRequest *r in [pending copy])
        if ([i containsObject:r.identifier]) {
            [pending removeObject:r];
            LOG(@"no longer %@", r.identifier);
        }
}
- (void)getDeliveredNotificationsWithCompletionHandler:(void (^)(NSArray *))d {
    d([delivered copy]);
}
- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray *)i {
    for (UNNotification *n in [delivered copy])
        if ([i containsObject:n.request.identifier]) {
            [delivered removeObject:n];
            LOG(@"took back %@", n.request.identifier);
        }
}
- (void)setBadgeCount:(NSInteger)n withCompletionHandler:(void (^)(NSError *))d {
    LOG(@"badge %ld", (long)n);
    d(nil);
}
@end
static int shown_as;
int fake_shown_as(void) { return shown_as; }
void fake_notice(NSString *how, NSString *id_, NSString *thread, NSDictionary *info, NSString *action) {
    UNNotificationContent *c = [UNNotificationContent new];
    c->_i = info;
    c->_thread = thread;
    UNNotification *n = [UNNotification new];
    n->_r = [UNNotificationRequest requestWithIdentifier:id_ content:c trigger:nil];
    UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
    if ([how isEqual:@"front"]) {
        [delivered addObject:n];
        [center.delegate userNotificationCenter:center willPresentNotification:n withCompletionHandler:^(UNNotificationPresentationOptions o) { shown_as = (int)o; }];
        return;
    }
    UNNotificationResponse *r = [UNNotificationResponse new];
    r->_n = n;
    r->_a = action;
    [center.delegate userNotificationCenter:center didReceiveNotificationResponse:r withCompletionHandler:^{ LOG(@"answered"); }];
}

/* ---- sound and the player ---- */
AVAudioSessionCategory const AVAudioSessionCategoryAmbient = @"ambient", AVAudioSessionCategorySoloAmbient = @"solo", AVAudioSessionCategoryPlayback = @"playback";
@implementation AVAudioSession {
    NSString *_c;
}
+ (AVAudioSession *)sharedInstance {
    static AVAudioSession *one;
    return one ?: (one = [self new]);
}
- (NSString *)category {
    return _c ?: AVAudioSessionCategorySoloAmbient;
}
- (BOOL)setCategory:(NSString *)c error:(NSError **)e {
    (void)e;
    _c = c;
    LOG(@"sound %@", c);
    return YES;
}
- (BOOL)setActive:(BOOL)a error:(NSError **)e {
    (void)a, (void)e;
    return YES;
}
- (BOOL)setActive:(BOOL)a withOptions:(NSUInteger)o error:(NSError **)e {
    (void)e;
    LOG(@"sound active %d %lu", a, (unsigned long)o);
    return YES;
}
@end
NSString *const MPMediaItemPropertyTitle = @"title", *const MPMediaItemPropertyArtist = @"artist", *const MPMediaItemPropertyAlbumTitle = @"album",
                *const MPNowPlayingInfoPropertyPlaybackRate = @"rate";
@implementation MPRemoteCommandEvent
@end
@implementation MPRemoteCommand {
    id _h;
}
@synthesize enabled;
- (id)addTargetWithHandler:(MPRemoteCommandHandlerStatus (^)(MPRemoteCommandEvent *))h {
    _h = [h copy];
    return _h;
}
- (void)removeTarget:(id)t {
    if (t == _h) _h = nil;
}
- (NSInteger)fake {
    return _h ? ((MPRemoteCommandHandlerStatus(^)(MPRemoteCommandEvent *))_h)(nil) : -1;
}
@end
@implementation MPRemoteCommandCenter
+ (MPRemoteCommandCenter *)sharedCommandCenter {
    static MPRemoteCommandCenter *one;
    if (!one) {
        one = [self new];
        one->_playCommand = [MPRemoteCommand new];
        one->_pauseCommand = [MPRemoteCommand new];
        one->_stopCommand = [MPRemoteCommand new];
        one->_togglePlayPauseCommand = [MPRemoteCommand new];
    }
    return one;
}
@end
@implementation MPNowPlayingInfoCenter
@synthesize nowPlayingInfo, playbackState;
+ (MPNowPlayingInfoCenter *)defaultCenter {
    static MPNowPlayingInfoCenter *one;
    return one ?: (one = [self new]);
}
@end
void (^fake_cellular)(CTCellularDataRestrictedState);
@implementation CTCellularData
- (id)cellularDataRestrictionDidUpdateNotifier {
    return fake_cellular;
}
- (void)setCellularDataRestrictionDidUpdateNotifier:(id)n {
    fake_cellular = n;
}
@end

/* ---- letters ---- */
CFStringEncoding CFStringConvertIANACharSetNameToEncoding(CFStringRef name) {
    NSDictionary *all = @{
        @"utf-8" : @(NSUTF8StringEncoding),
        @"utf-16" : @(NSUTF16StringEncoding),
        @"utf-16le" : @(NSUTF16LittleEndianStringEncoding),
        @"utf-16be" : @(NSUTF16BigEndianStringEncoding),
        @"windows-1252" : @(NSWindowsCP1252StringEncoding)
    };
    NSNumber *n = all[((__bridge NSString *)name).lowercaseString];
    return n ? n.unsignedIntValue : kCFStringEncodingInvalidId;
}
NSStringEncoding CFStringConvertEncodingToNSStringEncoding(CFStringEncoding e) { return e; }
NSString *const NSStringEncodingDetectionSuggestedEncodingsKey = @"suggested", *const NSStringEncodingDetectionUseOnlySuggestedEncodingsKey = @"only";
@implementation NSString (Detection)
+ (NSStringEncoding)stringEncodingForData:(NSData *)d encodingOptions:(NSDictionary *)o convertedString:(NSString **)s usedLossyConversion:(BOOL *)l {
    if (l) *l = YES;
    NSMutableString *out = [NSMutableString string];
    for (NSUInteger i = 0; i < d.length; i++) {
        uint8_t b = ((const uint8_t *)d.bytes)[i];
        if (b < 0x80) [out appendFormat:@"%c", b];
        else [out appendString:@"\ufffd"];
    }
    *s = out;
    return [[o[NSStringEncodingDetectionSuggestedEncodingsKey] firstObject] unsignedIntegerValue];
}
@end
