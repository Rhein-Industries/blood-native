// Ported from nsh crates/nsh-platform-ios/src/picker.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The system's pickers for photos and for documents. Both run outside of the app, which sees only what the user
 * picks and needs no permission for that. */
#import "uikit_ask.h"
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

/* ---- photos ---- */

@interface BNPhotos : NSObject <PHPickerViewControllerDelegate, UIAdaptivePresentationControllerDelegate> {
@public
    NSString *tag;
    SysPick pick;
    BOOL over;
}
@end

static void nothing_picked(NSString *tag) { sys_tell_pictures(tag, @[], 0); }

@implementation BNPhotos
/* Also when the user picked none. */
- (void)picker:(PHPickerViewController *)picker didFinishPicking:(NSArray<PHPickerResult *> *)results {
    [picker dismissViewControllerAnimated:YES completion:nil];
    if (over) return;
    over = YES;
    NSString *t = tag;
    SysPick how = pick;
    NSUInteger asked = results.count;
    NSMutableDictionary<NSNumber *, NSArray *> *ready = [NSMutableDictionary dictionary];
    dispatch_group_t all = dispatch_group_create();
    for (NSUInteger i = 0; i < asked; i++) {
        NSItemProvider *p = results[i].itemProvider;
        NSString *name = p.suggestedName;
        dispatch_group_enter(all);
        [p loadFileRepresentationForTypeIdentifier:UTTypeImage.identifier completionHandler:^(NSURL *file, NSError *e) {
            (void)e;
            @autoreleasepool {
                /* The file is gone when this returns. */
                NSString *whole = name.length ? [name stringByAppendingPathExtension:file.pathExtension] : nil;
                NSURL *kept = file ? sys_keep(file, whole ?: file.lastPathComponent, NO) : nil;
                NSArray *one = kept ? sys_prepare(kept, how) : nil;
                if (kept && ![one.firstObject isEqual:kept.path]) [NSFileManager.defaultManager removeItemAtURL:kept.URLByDeletingLastPathComponent error:NULL];
                if (one) @synchronized (ready) { ready[@(i)] = one; }
            }
            dispatch_group_leave(all);
        }];
    }
    dispatch_group_notify(all, dispatch_get_main_queue(), ^{
        NSMutableArray<NSArray *> *in_order = [NSMutableArray array];
        for (NSUInteger i = 0; i < asked; i++) if (ready[@(i)]) [in_order addObject:ready[@(i)]];
        sys_tell_pictures(t, in_order, asked);
    });
}
- (void)nothing {
    if (over) return;
    over = YES;
    nothing_picked(tag);
}
/* The user pulled it down. */
- (void)presentationControllerDidDismiss:(UIPresentationController *)c { (void)c; [self nothing]; }
/* It was taken away. */
- (void)dealloc { [self nothing]; }
@end

void sys_pictures(NSString *tag, In *in) {
    BNPhotos *d = [BNPhotos new];
    d->tag = tag;
    d->pick = sys_pick(in);
    PHPickerConfiguration *c = [[PHPickerConfiguration alloc] init];
    c.filter = PHPickerFilter.imagesFilter;
    c.selectionLimit = (NSInteger)d->pick.limit;
    /* The other one has the system make a JPEG of what others cannot read. */
    c.preferredAssetRepresentationMode = d->pick.keeps ? PHPickerConfigurationAssetRepresentationModeCurrent : PHPickerConfigurationAssetRepresentationModeCompatible;
    if (d->pick.limit > 1) c.selection = PHPickerConfigurationSelectionOrdered;
    PHPickerViewController *p = [[PHPickerViewController alloc] initWithConfiguration:c];
    p.delegate = d;
    sys_present(p, d, nil);
}

/* ---- documents ---- */

@interface BNDocuments : NSObject <UIDocumentPickerDelegate, UIAdaptivePresentationControllerDelegate> {
@public
    NSString *tag;
    BOOL folders, over;
}
@end
@implementation BNDocuments
- (void)picked:(NSArray<NSURL *> *)files {
    if (over) return;
    over = YES;
    /* A folder stays where it is, and the app may look into it from here on until it ends. */
    if (folders) for (NSURL *u in files) [u startAccessingSecurityScopedResource];
    sys_tell_files(tag, files);
}
- (void)documentPicker:(UIDocumentPickerViewController *)c didPickDocumentsAtURLs:(NSArray<NSURL *> *)files { (void)c; [self picked:files]; }
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)c { (void)c; [self picked:@[]]; }
- (void)presentationControllerDidDismiss:(UIPresentationController *)c { (void)c; [self picked:@[]]; }
- (void)dealloc { [self picked:@[]]; }
@end

void sys_files(uint8_t kind, NSString *tag, In *in) {
    if (kind == BN_ASK_SAVE) { sys_failed(tag, BN_NO_UNAVAILABLE, @"iOS gives an app no place to save to: write the file and share it, which offers “Save to Files”"); return; }
    /* The picker has no place for a title or for words on its button. */
    sys_text(in), sys_text(in);
    NSString *folder = sys_text(in);
    sys_text(in);
    NSMutableArray<UTType *> *types = [NSMutableArray array];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) {
        sys_text(in);
        for (NSString *e in sys_texts(in)) { UTType *t = [UTType typeWithFilenameExtension:e]; if (t) [types addObject:t]; }
    }
    BOOL folders = sys_u8(in) != 0, several = sys_u8(in) != 0;
    if (folders) [types setArray:@[UTTypeFolder]];
    else if (!types.count) [types addObject:UTTypeData];
    /* iOS makes copies of files, but not of folders. */
    UIDocumentPickerViewController *p = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types asCopy:!folders];
    BNDocuments *d = [BNDocuments new];
    d->tag = tag;
    d->folders = folders;
    p.delegate = d;
    p.allowsMultipleSelection = several;
    if (folder.length) p.directoryURL = [NSURL fileURLWithPath:folder isDirectory:YES];
    sys_present(p, d, nil);
}
