// Ported from nsh crates/nsh-platform-apple/src/notifications.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Requests and events as bytes, on macOS and iOS. */
#import "apple.h"
#include <math.h>

static const uint8_t *part(In *in, size_t n) {
    if ((size_t)(in->end - in->at) < n) { in->at = in->end; return NULL; }
    const uint8_t *p = in->at;
    in->at += n;
    return p;
}
uint8_t sys_u8(In *in) { const uint8_t *p = part(in, 1); return p ? *p : 0; }
uint32_t sys_u32(In *in) { uint32_t x = 0; const uint8_t *p = part(in, 4); if (p) memcpy(&x, p, 4); return x; }
double sys_f64(In *in) { double x = 0; const uint8_t *p = part(in, 8); if (p) memcpy(&x, p, 8); return x; }
double sys_maybe(In *in) { return sys_u8(in) ? sys_f64(in) : NAN; }
NSData *sys_bytes(In *in) {
    size_t n = sys_u32(in), left = (size_t)(in->end - in->at);
    if (n > left) n = left;
    const uint8_t *p = part(in, n);
    return [NSData dataWithBytes:p length:n];
}
NSString *sys_text(In *in) { return [[NSString alloc] initWithData:sys_bytes(in) encoding:NSUTF8StringEncoding] ?: @""; }
NSString *sys_maybe_text(In *in) { return sys_u8(in) ? sys_text(in) : nil; }
NSArray<NSString *> *sys_texts(In *in) {
    NSMutableArray *all = [NSMutableArray array];
    for (uint32_t n = sys_u32(in); n > 0 && in->at < in->end; n--) [all addObject:sys_text(in)];
    return all;
}

NSMutableData *sys_event(uint8_t kind, NSString *tag) {
    NSMutableData *o = [NSMutableData data];
    sys_put_u8(o, kind);
    sys_put_text(o, tag);
    return o;
}
void sys_put_u8(NSMutableData *o, uint8_t x) { [o appendBytes:&x length:1]; }
void sys_put_u32(NSMutableData *o, uint32_t x) { [o appendBytes:&x length:4]; }
void sys_put_f64(NSMutableData *o, double x) { [o appendBytes:&x length:8]; }
void sys_put_maybe(NSMutableData *o, double x) { sys_put_u8(o, !isnan(x)); if (!isnan(x)) sys_put_f64(o, x); }
void sys_put_bytes(NSMutableData *o, NSData *bytes) { sys_put_u32(o, (uint32_t)bytes.length); if (bytes) [o appendData:bytes]; }
/* Half of a letter that takes two units becomes a mark instead of taking the whole text with it. */
void sys_put_text(NSMutableData *o, NSString *text) { sys_put_bytes(o, [text dataUsingEncoding:NSUTF8StringEncoding] ?: [text dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:YES]); }
void sys_put_texts(NSMutableData *o, NSArray<NSString *> *all) {
    sys_put_u32(o, (uint32_t)all.count);
    for (NSString *s in all) sys_put_text(o, s);
}
void sys_tell(NSMutableData *o) { bn_post((const uint8_t *)"system", 6, o.bytes, o.length); }

void sys_done(NSString *tag) { sys_tell(sys_event(BN_TELL_DONE, tag)); }
void sys_failed(NSString *tag, uint8_t reason, NSString *why) {
    NSMutableData *o = sys_event(BN_TELL_FAILED, tag);
    sys_put_u8(o, reason);
    sys_put_text(o, why);
    sys_tell(o);
}
void sys_failed_with(NSString *tag, NSError *error) {
    uint8_t reason = BN_NO_BROKEN;
    if ([error.domain isEqual:NSCocoaErrorDomain]) {
        if (error.code == NSFileNoSuchFileError || error.code == NSFileReadNoSuchFileError) reason = BN_NO_MISSING;
        if (error.code == NSFileReadNoPermissionError || error.code == NSFileWriteNoPermissionError || error.code == NSUserCancelledError) reason = BN_NO_DENIED;
        if (error.code == NSFeatureUnsupportedError) reason = BN_NO_UNAVAILABLE;
    }
    sys_failed(tag, reason, error.localizedDescription ?: @"the system does not say why");
}
void sys_none(NSString *tag, NSString *what) { sys_failed(tag, BN_NO_UNAVAILABLE, [@"this system has no " stringByAppendingString:what]); }

/* ---- dictionaries ---- */

static id plain(id x) {
    if ([x isKindOfClass:[NSString class]]) return x;
    if ([x isKindOfClass:[NSNumber class]]) return isfinite([x doubleValue]) ? x : NSNull.null;
    if ([x isKindOfClass:[NSArray class]]) {
        NSMutableArray *out = [NSMutableArray array];
        for (id one in (NSArray *)x) [out addObject:plain(one)];
        return out;
    }
    if (![x isKindOfClass:[NSDictionary class]]) return NSNull.null;
    NSMutableDictionary *out = [NSMutableDictionary dictionary];
    for (id key in (NSDictionary *)x) if ([key isKindOfClass:[NSString class]]) out[key] = plain(x[key]);
    return out;
}
NSString *sys_json(NSDictionary *all) {
    NSData *d = [NSJSONSerialization dataWithJSONObject:plain(all ?: @{}) options:NSJSONWritingSortedKeys error:NULL];
    return d ? [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] : @"{}";
}
