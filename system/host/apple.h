/* What macOS and iOS share of system_host.h: the files apple*.m, which need nothing of AppKit or UIKit. macos.h
 * includes this one, and so do the files in mobile/ios. */
#ifndef BN_SYSTEM_APPLE_H
#define BN_SYSTEM_APPLE_H
#include "system_host.h"
#import <Foundation/Foundation.h>

/* Reads a request. What is missing reads as nothing. */
typedef struct {
    const uint8_t *at, *end;
} In;
uint8_t sys_u8(In *in);
uint32_t sys_u32(In *in);
double sys_f64(In *in);
double sys_maybe(In *in); /* a flag and, if it is 1, a number, else NaN */
NSString *sys_text(In *in);
NSString *sys_maybe_text(In *in); /* nil if there is none */
NSArray<NSString *> *sys_texts(In *in);
NSData *sys_bytes(In *in);

/* Writes an event. All of these may be used on any thread. */
NSMutableData *sys_event(uint8_t kind, NSString *tag);
void sys_put_u8(NSMutableData *o, uint8_t x);
void sys_put_u32(NSMutableData *o, uint32_t x);
void sys_put_f64(NSMutableData *o, double x);
void sys_put_maybe(NSMutableData *o, double x); /* NaN for none */
void sys_put_bytes(NSMutableData *o, NSData *bytes);
void sys_put_text(NSMutableData *o, NSString *text);
void sys_put_texts(NSMutableData *o, NSArray<NSString *> *all);
void sys_tell(NSMutableData *o);
void sys_done(NSString *tag);
void sys_failed(NSString *tag, uint8_t reason, NSString *why); /* `reason` is a BN_NO_* */
void sys_failed_with(NSString *tag, NSError *error);
void sys_none(NSString *tag, NSString *what); /* "this system has no ..." */
/* What came as a dictionary, as JSON. What JSON has no form for, such as a date, is null there. */
NSString *sys_json(NSDictionary *all);

/* apple_notices.m */
void sys_notices_begin(void); /* before the app has finished launching, or the press that started it is lost */
void sys_notices(uint8_t kind, NSString *tag, In *in);

/* apple_pictures.m */
typedef struct { uint32_t limit, largest; double quality; BOOL keeps; } SysPick;
SysPick sys_pick(In *in); /* what follows the tag of PICTURES */
/* The picture in a file made ready: its path, name, type, width and height. nil if it cannot be read. On any
 * thread. */
NSArray *sys_prepare(NSURL *from, SysPick pick);
/* Answers with those that are ready. `asked` is how many files there were. */
void sys_tell_pictures(NSString *tag, NSArray<NSArray *> *ready, NSUInteger asked);

/* apple_media.m */
void sys_media(NSString *tag, In *in);
void sys_media_stop(void);
void sys_handoff(NSString *tag, In *in);
void sys_handoff_stop(void);
NSString *sys_continued(NSUserActivity *activity); /* the address in one from another device, or nil */
#endif
