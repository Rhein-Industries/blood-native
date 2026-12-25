/* What the checks of the AppKit host share: a buffer to write changes to, what the host sent, and
 * a user. Every check starts with an empty page, which is view 1. */
#ifndef BLOOD_NATIVE_APPKIT_CHECKS_H
#define BLOOD_NATIVE_APPKIT_CHECKS_H

#import "appkit_host.h"
#import <objc/runtime.h>

extern uint8_t wire[4 << 20];
extern size_t used;
void put(const void *p, size_t n);
void u8(int v);
void u16(int v);
void u32(uint32_t v);
void u64(uint64_t v);
void f32(double v);
void f64(double v);
void str(const char *s);

void begin(void);
void order(int op);      /* begins an operation; what it says follows */
void close_order(void);  /* the end of the buffer */
void apply(void);
void make(uint64_t id, uint64_t parent, uint64_t after, int kind, float x, float y, float w, float h);
void make_overlay(uint64_t id, uint64_t after, int layer, float x, float y, float w, float h);
void frame(uint64_t id, double x, double y, double w, double h);
void move(uint64_t id, uint64_t after);
void take_away(uint64_t id);
void wants(uint64_t id, uint32_t w);
void focus_on(uint64_t id);
enum { COLOR = 1, OPACITY = 64, CLIP = 128, TRANSFORM = 256, INERT = 4096, ANIMATED = 8192 };
/* What the flags promise has to follow, in the order of the flags. */
void look(uint64_t id, uint32_t flags);
void transform(double x, double y, double sx, double sy, double turn, double origin);
void style(void);
void content(uint64_t id);
void close_content(void);
void text(uint64_t id, const char *s, BOOL selectable);
enum { PLAIN = 0, SECRET = 1, LINES = 2, READ_ONLY = 4 };
void field(uint64_t id, const char *s, int how, uint32_t most);
void control(uint64_t id, int kind, double value, const char *label);
void scrolls(uint64_t id, int x, int y, BnScroll more); /* a node that scrolls so. `by_user` and the zoom of nothing said are as usual */

void check(BOOL ok, const char *what, const char *file, int line);
#define CHECK(x) check((x) != 0, #x, __FILE_NAME__, __LINE__)

typedef struct { int kind; uint64_t id; double a, b, c, d; uint32_t mods, code; char text[256]; } Seen;
extern Seen seen[512];
extern int count;
void run(double ms); /* lets the host work for so long and keeps what it sent */
const Seen *event(int kind, uint64_t id);
BOOL got(int kind, uint64_t id);
BOOL said(int kind, uint64_t id, const char *text);
int number_of(int kind);
NSString *dump(void);
BOOL shows(NSString *line);
NSString *order_in(uint64_t id);

NSPoint spot(double x, double y);
uint64_t under(double x, double y);
extern NSEventModifierFlags held_down; /* with the mouse */
NSEvent *mouse_event(NSEventType t, double x, double y, int clicks);
void mouse(NSEventType t, double x, double y, int clicks);
void click(double x, double y, int clicks);
void key(unichar c, NSEventModifierFlags mods);
void half_key(unichar c, NSEventModifierFlags mods, BOOL down);
BOOL probe(uint32_t what, uint64_t id, double a, const char *s);
BOOL enter(uint64_t id, const char *s); /* types `s` at the end of a field */
BOOL press_key(const char *name, uint32_t mods);

/* Something dragged in from another app. */
@interface Dragged : NSObject {
@public
    NSPasteboard *board;
    NSPoint at;
    NSDragOperation allows;
}
@end

#ifdef GNUSTEP
/* What a view tells VoiceOver, which only AppKit declares for every view. */
@interface BNView (Spoken)
@property (readonly) NSString *accessibilityRole, *accessibilitySubrole, *accessibilityLabel, *accessibilityHelp, *accessibilityIdentifier;
@property (readonly) id accessibilityValue;
@property (readonly) BOOL isAccessibilityElement, isAccessibilityEnabled, isAccessibilityExpanded;
@property (getter=isAccessibilityFocused) BOOL accessibilityFocused;
- (BOOL)accessibilityPerformPress;
- (BOOL)accessibilityPerformShowMenu;
- (NSRect)accessibilityFrame;
- (BOOL)accessibilityPerformIncrement;
- (NSString *)accessibilityValueDescription;
- (id)accessibilityMinValue;
- (id)accessibilityMaxValue;
- (NSArray *)accessibilitySelectedChildren;
- (NSArray *)accessibilityLinkedUIElements;
- (id)accessibilityHitTest:(NSPoint)p;
@end
@interface NSAccessibilityElement (Spoken)
@property (readonly) NSString *accessibilityRole, *accessibilityLabel;
@property (readonly) id accessibilityValue, accessibilityParent;
- (NSURL *)accessibilityURL;
- (NSRect)accessibilityFrame;
- (BOOL)accessibilityPerformPress;
@end
#endif
@interface NSObject (BnWebAttributes)
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)name;
@end

/* What an element says; `flags` are those of bn_access, and what they promise has to follow. */
void said_of(uint64_t id, int role, uint32_t flags, int checked, int selected, int pressed, const char *label, const char *hint, const char *value);
void link_part(const char *s, const char *to); /* one span of a text */

uint32_t pixel(double x, double y);
BOOL near(uint32_t a, uint32_t b, int most); /* in no part of the color further apart */

typedef struct { const char *name; void (*run)(void); } Check;
extern const Check app_checks[], canvas_checks[], input_checks[], look_checks[], rough_checks[], touch_checks[], typing_checks[]; /* up to one without a name */

/* A red point as a picture inside its address. */
#define RED_DOT "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg=="

#endif
