// Ported from nsh crates/nsh-platform-ios/src/system.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Message boxes, lists of actions, a question for a line of text, and sharing with other apps. */
#import "uikit_ask.h"

static NSMutableData *chosen(NSString *tag, uint32_t button, NSString *text) {
    NSMutableData *o = sys_event(BN_TELL_CHOSEN, tag);
    sys_put_u32(o, button);
    sys_put_text(o, text ?: @"");
    return o;
}

/* While nothing is in a field that is needed only the cancel button works. */
@interface BNNeeded : NSObject
@end
@implementation BNNeeded {
    __weak UIAlertController *_alert;
    BNAnswer *_answer;
    BOOL _needed;
}
- (instancetype)initFor:(UIAlertController *)alert answer:(BNAnswer *)answer needed:(BOOL)needed {
    if (!(self = [super init])) return nil;
    _alert = alert;
    _answer = answer;
    _needed = needed;
    if (needed) {
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(typed:) name:UITextFieldTextDidChangeNotification object:alert.textFields.firstObject];
        [self typed:nil];
    }
    return self;
}
- (void)typed:(NSNotification *)n {
    (void)n;
    BOOL empty = !_alert.textFields.firstObject.text.length;
    for (UIAlertAction *a in _alert.actions) a.enabled = !empty || a.style == UIAlertActionStyleCancel;
}
- (void)dealloc { [NSNotificationCenter.defaultCenter removeObserver:self]; }
@end

void sys_alert(NSString *tag, In *in) {
    NSString *title = sys_text(in), *text = sys_text(in);
    NSArray<NSString *> *buttons = sys_texts(in);
    uint32_t cancel = sys_u32(in), preferred = sys_u32(in);
    BOOL asks = sys_u8(in) != 0;
    NSString *content = asks ? sys_text(in) : nil, *hint = asks ? sys_text(in) : nil;
    BOOL secret = asks && sys_u8(in), needed = asks && sys_u8(in);
    uint32_t loses = sys_u32(in);
    BOOL sheet = sys_u8(in) != 0;
    CGRect at = sys_rect(in);
    if (sheet && asks) { sys_failed(tag, BN_NO_INVALID, @"a list of actions has no field"); return; }

    UIAlertController *a = [UIAlertController alertControllerWithTitle:title.length ? title : nil message:text.length ? text : nil
                                                        preferredStyle:sheet ? UIAlertControllerStyleActionSheet : UIAlertControllerStyleAlert];
    BNAnswer *answer = [BNAnswer otherwise:chosen(tag, BN_SYS_NONE, nil)];
    __weak UIAlertController *shown = a;
    void (^add)(NSString *, UIAlertActionStyle, uint32_t) = ^(NSString *label, UIAlertActionStyle style, uint32_t n) {
        [a addAction:[UIAlertAction actionWithTitle:label style:style handler:^(UIAlertAction *x) {
            (void)x;
            [answer give:chosen(tag, n, asks ? shown.textFields.firstObject.text : nil)];
        }]];
    };
    for (uint32_t i = 0; i < buttons.count; i++) add(buttons[i], i == cancel ? UIAlertActionStyleCancel : i == loses ? UIAlertActionStyleDestructive : UIAlertActionStyleDefault, i);
    if (!buttons.count) add(bn_word(@"OK"), UIAlertActionStyleCancel, BN_SYS_NONE);
    /* On an iPad a press beside the bubble counts as the cancel button, which is not drawn there. */
    else if (sheet && cancel >= buttons.count && UIDevice.currentDevice.userInterfaceIdiom != UIUserInterfaceIdiomPhone) add(bn_word(@"Cancel"), UIAlertActionStyleCancel, BN_SYS_NONE);
    if (!sheet && preferred < buttons.count) a.preferredAction = a.actions[preferred];
    if (asks) {
        [a addTextFieldWithConfigurationHandler:^(UITextField *f) {
            f.text = content;
            f.placeholder = hint;
            f.secureTextEntry = secret;
        }];
    }
    if (sheet) sys_point(a, at);
    sys_present(tag, a, [[BNNeeded alloc] initFor:a answer:answer needed:needed]);
}

/* ---- sharing ---- */

/* Something to share with a title for those who want one, such as the subject of a mail. */
@interface BNShared : NSObject <UIActivityItemSource> {
@public
    id item;
    NSString *title;
}
@end
@implementation BNShared
- (id)activityViewControllerPlaceholderItem:(UIActivityViewController *)c { (void)c; return item; }
- (id)activityViewController:(UIActivityViewController *)c itemForActivityType:(UIActivityType)type { (void)c, (void)type; return item; }
- (NSString *)activityViewController:(UIActivityViewController *)c subjectForActivityType:(UIActivityType)type { (void)c, (void)type; return title; }
@end

static NSMutableData *ended(NSString *tag, BOOL shared, NSString *with) {
    NSMutableData *o = sys_event(BN_TELL_SHARE_ENDED, tag);
    sys_put_u8(o, shared);
    sys_put_text(o, with ?: @"");
    return o;
}

void sys_share(NSString *tag, In *in) {
    NSString *title = sys_text(in), *text = sys_text(in), *address = sys_text(in);
    NSArray<NSString *> *paths = sys_texts(in);
    CGRect at = sys_rect(in);
    NSMutableArray *what = [NSMutableArray array];
    if (text.length) [what addObject:text];
    if (address.length && [NSURL URLWithString:address]) [what addObject:[NSURL URLWithString:address]];
    for (NSString *p in paths) {
        if (![NSFileManager.defaultManager fileExistsAtPath:p]) { sys_failed(tag, BN_NO_MISSING, [NSString stringWithFormat:@"“%@” does not exist", p]); return; }
        [what addObject:[NSURL fileURLWithPath:p]];
    }
    if (!what.count) { sys_failed(tag, BN_NO_INVALID, @"there is nothing to share"); return; }
    NSMutableArray<BNShared *> *items = [NSMutableArray array];
    for (id one in what) {
        BNShared *s = [BNShared new];
        s->item = one;
        s->title = title;
        [items addObject:s];
    }
    UIActivityViewController *c = [[UIActivityViewController alloc] initWithActivityItems:items applicationActivities:nil];
    BNAnswer *answer = [BNAnswer otherwise:ended(tag, NO, nil)];
    c.completionWithItemsHandler = ^(UIActivityType type, BOOL completed, NSArray *back, NSError *e) {
        (void)back, (void)e;
        /* One that was chosen and given up leaves the sheet open. */
        if (completed || !type) [answer give:ended(tag, completed, completed ? type : nil)];
    };
    sys_point(c, at);
    sys_present(tag, c, nil);
}
