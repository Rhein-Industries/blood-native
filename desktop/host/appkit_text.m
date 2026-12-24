// Ported from nsh crates/nsh-platform-macos/src/text.rs and nsh-core/src/style.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Text: fonts, lines and measuring. TextKit breaks the lines and draws the glyphs; where each line
 * goes is worked out here, so that line heights are centered as in CSS and a text is drawn exactly
 * as it was measured. */
#import "appkit_host.h"
#include <math.h>

static NSString *const LINE_HEIGHT = @"BNLineHeight", *const BACK = @"BNBackground", *const LINK = @"BNLink";

/* ---- fonts ---- */

static NSFontWeight weight_of(uint16_t w) {
    return w < 150 ? NSFontWeightUltraLight : w < 250 ? NSFontWeightThin : w < 350 ? NSFontWeightLight : w < 450 ? NSFontWeightRegular
         : w < 550 ? NSFontWeightMedium : w < 650 ? NSFontWeightSemibold : w < 750 ? NSFontWeightBold : w < 850 ? NSFontWeightHeavy : NSFontWeightBlack;
}

static NSFont *designed(NSFontDescriptorSystemDesign design, CGFloat size, NSFontWeight weight) {
    NSFont *plain = [NSFont systemFontOfSize:size weight:weight];
#ifndef GNUSTEP
    NSFontDescriptor *d = [plain.fontDescriptor fontDescriptorWithDesign:design];
    if (d) return [NSFont fontWithDescriptor:d size:size] ?: plain;
#else
    (void)design;
#endif
    return plain;
}

/* A font of the family `name`, or nil if it is not there. The names of kinds that CSS has stand for
 * the system's own designs, unless they are in quotes. */
static NSFont *family(NSString *name, BOOL quoted, CGFloat size, NSFontWeight weight) {
    NSString *low = quoted ? @"" : name.lowercaseString;
    if ([@[@"monospace", @"ui-monospace"] containsObject:low]) return [NSFont monospacedSystemFontOfSize:size weight:weight];
    if ([@[@"serif", @"ui-serif"] containsObject:low]) return designed(NSFontDescriptorSystemDesignSerif, size, weight);
    if ([low isEqual:@"ui-rounded"]) return designed(NSFontDescriptorSystemDesignRounded, size, weight);
    if ([@[@"system-ui", @"-apple-system", @"ui-sans-serif", @"sans-serif", @"sans"] containsObject:low]) return [NSFont systemFontOfSize:size weight:weight];
#ifdef GNUSTEP
    NSFont *f = [[NSFontManager sharedFontManager] fontWithFamily:name traits:weight >= NSFontWeightSemibold ? NSBoldFontMask : 0 weight:5 size:size];
#else
    NSFontDescriptor *d = [NSFontDescriptor fontDescriptorWithFontAttributes:@{NSFontFamilyAttribute: name, NSFontTraitsAttribute: @{NSFontWeightTrait: @(weight)}}];
    NSFont *f = [NSFont fontWithDescriptor:d size:size];
#endif
    /* A family that is not there turns into some other one. */
    return [f.familyName caseInsensitiveCompare:name] == NSOrderedSame ? f : nil;
}

/* Where the name in quotes that starts at `from` ends. A quote after a backslash is part of it. */
static NSUInteger closing(NSString *s, NSUInteger from, unichar quote) {
    for (NSUInteger i = from; i < s.length; i++) {
        unichar c = [s characterAtIndex:i];
        if (c == quote) return i;
        if (c == '\\') i++;
    }
    return s.length;
}

static NSString *unescaped(NSString *s) {
    NSMutableString *out = [NSMutableString string];
    for (NSUInteger i = 0; i < s.length; i++) {
        if ([s characterAtIndex:i] == '\\' && ++i == s.length) break;
        [out appendString:[s substringWithRange:NSMakeRange(i, 1)]];
    }
    return out;
}

/* All fonts of a list as in CSS: `"Avenir Next", Arial, sans-serif`. A name in quotes may hold a comma. */
static NSArray<NSFont *> *families(NSString *list, CGFloat size, NSFontWeight weight) {
    NSMutableArray *out = [NSMutableArray array];
    NSCharacterSet *space = NSCharacterSet.whitespaceAndNewlineCharacterSet;
    for (NSUInteger i = 0; i < list.length; i++) {
        unichar c = [list characterAtIndex:i];
        if (c == ',' || [space characterIsMember:c]) continue;
        BOOL quoted = c == '"' || c == '\'';
        NSRange rest = NSMakeRange(i + quoted, list.length - i - quoted);
        NSUInteger end = quoted ? closing(list, rest.location, c) : [list rangeOfString:@"," options:0 range:rest].location;
        if (end == NSNotFound) end = list.length;
        NSString *name = [list substringWithRange:NSMakeRange(rest.location, end - rest.location)];
        if (quoted) name = unescaped(name);
        name = [name stringByTrimmingCharactersInSet:space];
        NSFont *f = name.length ? family(name, quoted, size, weight) : nil;
        if (f) [out addObject:f];
        /* What follows a closing quote is not part of the name. */
        i = quoted && end < list.length ? [list rangeOfString:@"," options:0 range:NSMakeRange(end, list.length - end)].location : end;
        if (i == NSNotFound) break;
    }
    return out;
}

static NSFont *slanted(NSFont *f) { return [[NSFontManager sharedFontManager] convertFont:f toHaveTrait:NSItalicFontMask] ?: f; }

static NSCache<NSString *, NSFont *> *known;

void bn_forget_fonts(void) { [known removeAllObjects]; }

NSFont *bn_font(BnTextStyle t) {
    if (!known) known = [NSCache new];
    NSString *names = bn_string(t.family);
    NSString *key = [NSString stringWithFormat:@"%g %u %u %@", t.size, t.weight, t.italic, names];
    NSFont *f = [known objectForKey:key];
    if (f) return f;
    /* As the GTK host, no larger than 10000 points; no font can be opened at nearly nothing. */
    CGFloat size = t.size > 0 ? MAX(0.1, MIN(t.size, 10000)) : NSFont.systemFontSize;
    NSFontWeight weight = weight_of(t.weight ? t.weight : 400);
    NSMutableArray<NSFont *> *all = [NSMutableArray array];
    for (NSFont *one in families(names, size, weight)) [all addObject:t.italic ? slanted(one) : one];
    f = all.firstObject;
    if (!f) { f = [NSFont systemFontOfSize:size weight:weight]; if (t.italic) f = slanted(f); }
#ifndef GNUSTEP
    /* Letters that the first one lacks come from the others in the list, before the system's choice. */
    if (all.count > 1) {
        NSMutableArray *others = [NSMutableArray array];
        for (NSUInteger i = 1; i < all.count; i++) [others addObject:all[i].fontDescriptor];
        f = [NSFont fontWithDescriptor:[f.fontDescriptor fontDescriptorByAddingAttributes:@{NSFontCascadeListAttribute: others}] size:size] ?: f;
    }
#endif
    [known setObject:f forKey:key];
    return f;
}

static NSLayoutManager *ruler(void) {
    static NSLayoutManager *m;
    if (!m) m = [NSLayoutManager new];
    return m;
}

double bn_line_height(NSFont *f) { return [ruler() defaultLineHeightForFont:f]; }

/* ---- attributes ---- */

static BOOL in_word(unichar c) { return [NSCharacterSet.alphanumericCharacterSet characterIsMember:c] || c == '\'' || c == 0x2019; }

/* Only the first letters change, unlike in capitalizedString. */
static NSString *capitalized(NSString *s, BOOL *inside) {
    NSMutableString *out = [NSMutableString string];
    for (NSUInteger i = 0; i < s.length;) {
        NSRange r = [s rangeOfComposedCharacterSequenceAtIndex:i];
        NSString *one = [s substringWithRange:r];
        [out appendString:*inside ? one : one.uppercaseString];
        *inside = in_word([s characterAtIndex:i]);
        i = NSMaxRange(r);
    }
    return out;
}

NSString *bn_cased(NSString *s, uint8_t text_case, BOOL *inside_word) {
    return text_case == 1 ? s.uppercaseString : text_case == 2 ? s.lowercaseString : text_case == 3 ? capitalized(s, inside_word) : s;
}

static NSDictionary *attributes(BnTextStyle t) {
    NSFont *f = bn_font(t);
    NSMutableDictionary *a = [NSMutableDictionary dictionary];
    a[NSFontAttributeName] = f;
    a[NSForegroundColorAttributeName] = t.color ? bn_ns_color(t.color) : NSColor.labelColor;
    if (t.spacing != 0) a[NSKernAttributeName] = @(t.spacing);
    if (t.decoration & 1) a[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
    if (t.decoration & 2) a[NSStrikethroughStyleAttributeName] = @(NSUnderlineStyleSingle);
    if (t.bg & 0xff) a[BACK] = @(t.bg);
    if (t.line_height > 0) a[LINE_HEIGHT] = @(t.line_height);
    /* A family without an italic face is slanted. */
    if (t.italic && !([[NSFontManager sharedFontManager] traitsOfFont:f] & NSItalicFontMask)) a[NSObliquenessAttributeName] = @0.21;
    return a;
}

/* ---- lines ---- */

typedef struct {
    NSRange glyphs, chars;
    double x, y, w, h, base;   /* where the line goes, and its baseline below y */
    double from_x, from_base;  /* where TextKit has them */
} Line;

@implementation BNText {
    NSAttributedString *_all, *_shown;
    NSTextStorage *_store;
    NSLayoutManager *_manager;
    NSTextContainer *_container;
    NSFont *_font; /* of a line with nothing in it */
    double _line_height;
    Line *_lines;
    NSUInteger _count;
    double _overhang, _width, _slack;
    BOOL _laid_out, _para_rtl;
    NSRange _para; /* the paragraph that was looked at last */
}

- (instancetype)initWithAttributed:(NSAttributedString *)s style:(BnTextStyle)t {
    if ((self = [super init])) {
        _all = s;
        _font = bn_font(t);
        _line_height = t.line_height;
        _store = [NSTextStorage new];
        _manager = [NSLayoutManager new];
        _container = [[NSTextContainer alloc] initWithSize:NSMakeSize(1e7, 1e7)];
        _container.lineFragmentPadding = 0;
        [_manager addTextContainer:_container];
        [_store addLayoutManager:_manager];
        [s enumerateAttribute:NSFontAttributeName inRange:NSMakeRange(0, s.length) options:0 usingBlock:^(NSFont *f, NSRange r, BOOL *stop) {
            (void)r, (void)stop;
            self->_overhang = MAX(self->_overhang, ceil(f.pointSize / 2));
        }];
    }
    return self;
}

static NSParagraphStyle *paragraph(uint8_t align) {
    NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];
    /* Where the lines go is decided when they are known. */
    p.alignment = align == BN_ALIGN_JUSTIFY ? NSTextAlignmentJustified : NSTextAlignmentLeft;
    p.lineBreakMode = NSLineBreakByWordWrapping;
    return p;
}

- (instancetype)initWithText:(BnIn *)in {
    BnText t = bn_text(in);
    NSMutableAttributedString *all = [NSMutableAttributedString new];
    NSMutableString *given = [NSMutableString string];
    BnTextStyle first = {0};
    BOOL inside = NO, found = NO;
    for (uint32_t i = 0; i < t.spans && !in->bad; i++) {
        BnSpan s = bn_span(in);
        NSString *text = bn_string(s.text);
        if (i == 0) first = s.style;
        NSDictionary *a = attributes(s.style);
        if (s.link.len) {
            NSMutableDictionary *b = [a mutableCopy];
            b[LINK] = bn_string(s.link);
            a = b;
            found = YES;
        }
        [given appendString:text];
        [all appendAttributedString:[[NSAttributedString alloc] initWithString:bn_cased(text, s.style.text_case, &inside) attributes:a]];
    }
    [all addAttribute:NSParagraphStyleAttributeName value:paragraph(t.align) range:NSMakeRange(0, all.length)];
    if ((self = [self initWithAttributed:all style:first])) {
        head = t;
        plain = given;
        has_links = found;
    }
    return self;
}

- (instancetype)initWithString:(NSString *)s style:(BnTextStyle)t align:(uint8_t)align {
    NSMutableAttributedString *all = [[NSMutableAttributedString alloc] initWithString:s attributes:attributes(t)];
    [all addAttribute:NSParagraphStyleAttributeName value:paragraph(align) range:NSMakeRange(0, all.length)];
    if ((self = [self initWithAttributed:all style:t])) {
        head = (BnText){.align = align, .wrap = 1};
        plain = s;
    }
    return self;
}

- (void)dealloc { free(_lines); }
- (NSString *)shown { return _store.string; }
- (BOOL)hides {
    NSString *s = _all.string;
    NSUInteger n = s.length;
    while (n > 0 && [NSCharacterSet.newlineCharacterSet characterIsMember:[s characterAtIndex:n - 1]]) n--;
    return cut && n + 1 > _store.length; /* the last letter shown is the ellipsis */
}
- (NSUInteger)lines { return _count; }
- (double)overhang { return _overhang; }

- (void)show:(NSAttributedString *)s width:(double)width {
    /* A width of zero would mean that there is no limit. */
    _container.size = NSMakeSize(MAX(width, 1), 1e7);
    if (_shown != s) [_store setAttributedString:s];
    _shown = s;
    [_manager ensureLayoutForTextContainer:_container];
}

- (NSUInteger)countLines {
    NSUInteger n = 0, all = _manager.numberOfGlyphs;
    for (NSUInteger g = 0; g < all; n++) {
        NSRange r;
        [_manager lineFragmentRectForGlyphAtIndex:g effectiveRange:&r];
        g = MAX(NSMaxRange(r), g + 1);
    }
    return n + (_manager.extraLineFragmentTextContainer != nil || all == 0);
}

/* The text up to `end` and an ellipsis in the style of what comes before it. */
- (NSAttributedString *)cutAt:(NSUInteger)end {
    NSString *s = _all.string;
    while (end > 0 && [NSCharacterSet.whitespaceAndNewlineCharacterSet characterIsMember:[s characterAtIndex:end - 1]]) end--;
    NSMutableAttributedString *part = [[_all attributedSubstringFromRange:NSMakeRange(0, end)] mutableCopy];
    [part appendAttributedString:[[NSAttributedString alloc] initWithString:@"\u2026" attributes:[_all attributesAtIndex:end ? end - 1 : 0 effectiveRange:NULL]]];
    return part;
}

/* Takes letters away until the text ends in an ellipsis within `most` lines and `width`. */
- (void)cutFrom:(NSUInteger)end lines:(NSUInteger)most container:(double)container width:(double)width {
    cut = YES;
    for (;;) {
        [self show:[self cutAt:end] width:container];
        BOOL fits = [self countLines] <= most && (container <= width || NSMaxX([_manager usedRectForTextContainer:_container]) <= width + 0.01);
        if (fits || end == 0) return;
        end = [_all.string rangeOfComposedCharacterSequenceAtIndex:end - 1].location;
    }
}

- (void)layOut:(double)width slack:(double)slack {
    if (_laid_out && width == _width && slack == _slack) return;
    _laid_out = YES;
    cut = NO;
    _width = width;
    _slack = slack;
    _para = NSMakeRange(0, 0);
    BOOL breaks = head.wrap && width >= 0;
    double room = width >= 0 && width < 1e7 ? width : -1;
    if (width >= 0) width += slack;
    double container = breaks ? MIN(width, 1e7) : 1e7;
    [self show:_all width:container];
    if (_all.length && head.lines && [self countLines] > head.lines) {
        NSUInteger g = 0;
        NSRange r = {0, 0};
        for (uint32_t i = 0; i < head.lines; i++) {
            [_manager lineFragmentRectForGlyphAtIndex:g effectiveRange:&r];
            g = NSMaxRange(r);
        }
        [self cutFrom:NSMaxRange([_manager characterRangeForGlyphRange:r actualGlyphRange:NULL]) lines:head.lines container:container width:breaks || width < 0 ? container : width];
    } else if (_all.length && !head.wrap && head.lines == 1 && width >= 0 && NSMaxX([_manager usedRectForTextContainer:_container]) > width) {
        NSUInteger g = [_manager glyphIndexForPoint:NSMakePoint(width, 1) inTextContainer:_container];
        [self cutFrom:MIN([_manager characterIndexForGlyphAtIndex:g] + 1, _all.length) lines:1 container:container width:width];
    }
    [self placeLines];
    if (room < 0) room = w;
    /* Where a line starts goes by the system's language, not by its letters. */
    BOOL flip = bn_is_rtl();
    /* What is too long goes on where its lines end: to the left, if it is written that way. */
    BOOL right = head.align == BN_ALIGN_END ? !flip : head.align == BN_ALIGN_START && flip;
    left = right && w > room && [self rightToLeft:0] ? room - w : 0;
    for (NSUInteger i = 0; i < _count; i++) {
        Line *l = &_lines[i];
        double k = head.align == BN_ALIGN_CENTER ? 0.5 : head.align == BN_ALIGN_END ? !flip : head.align == BN_ALIGN_JUSTIFY ? 0 : flip;
        l->x = left + (MAX(room, w) - l->w) * k;
    }
}

/* Whether the paragraph around `at` begins with a letter that is written from right to left. */
- (BOOL)rightToLeft:(NSUInteger)at {
    NSString *s = _store.string;
    if (at >= s.length) return NO;
    if (NSLocationInRange(at, _para)) return _para_rtl;
    _para = [s paragraphRangeForRange:NSMakeRange(at, 0)];
    _para_rtl = NO;
    for (NSUInteger i = _para.location; i < NSMaxRange(_para); i++) {
        unichar c = [s characterAtIndex:i];
        if ((c >= 0x590 && c <= 0x8ff) || (c >= 0xfb1d && c <= 0xfdff) || (c >= 0xfe70 && c <= 0xfeff)) { _para_rtl = YES; break; }
        if ([NSCharacterSet.letterCharacterSet characterIsMember:c]) break;
    }
    return _para_rtl;
}

/* A line without a line height of its own is as high as TextKit has it, which is what a text view
 * does as well. Otherwise the space is shared between above and below, as in CSS. */
- (void)measure:(Line *)l fragment:(NSRect)f {
    __block double up = 0, down = 0;
    __block BOOL given = NO;
    void (^box)(NSFont *, double) = ^(NSFont *font, double height) {
        double a = font.ascender, d = -font.descender, lead = height > 0 ? (height - a - d) / 2 : 0;
        if (height > 0) given = YES;
        up = MAX(up, a + lead);
        down = MAX(down, d + lead);
    };
    if (l->chars.length) {
        [_store enumerateAttributesInRange:l->chars options:0 usingBlock:^(NSDictionary *a, NSRange r, BOOL *stop) {
            (void)r, (void)stop;
            box(a[NSFontAttributeName], [a[LINE_HEIGHT] doubleValue]);
        }];
    } else {
        box(_font, _line_height);
    }
    l->h = given ? up + down : f.size.height;
    l->base = given ? up : l->from_base;
}

- (void)placeLines {
    NSUInteger all = _manager.numberOfGlyphs, i = 0;
    _count = [self countLines];
    _lines = realloc(_lines, sizeof(Line) * (_count + 1));
    w = h = baseline = 0;
    for (NSUInteger g = 0; g < all && i < _count; i++) {
        Line *l = &_lines[i];
        NSRect f = [_manager lineFragmentRectForGlyphAtIndex:g effectiveRange:&l->glyphs];
        NSRect used = [_manager lineFragmentUsedRectForGlyphAtIndex:g effectiveRange:NULL];
        l->chars = [_manager characterRangeForGlyphRange:l->glyphs actualGlyphRange:NULL];
        l->from_x = used.origin.x;
        l->w = used.size.width;
        l->from_base = [_manager locationForGlyphAtIndex:g].y;
        /* A line break has no place of its own. */
        if ([[NSCharacterSet newlineCharacterSet] characterIsMember:[_store.string characterAtIndex:l->chars.location]]) l->from_base = f.size.height + _font.descender;
        [self measure:l fragment:f];
        l->from_base += f.origin.y;
        g = MAX(NSMaxRange(l->glyphs), g + 1);
    }
    if (i < _count) {
        double natural = bn_line_height(_font);
        _lines[i] = (Line){.glyphs = {all, 0}, .chars = {_store.length, 0}, .from_base = natural + _font.descender};
        [self measure:&_lines[i] fragment:NSMakeRect(0, 0, 0, natural)];
        i++;
    }
    _count = i;
    for (i = 0; i < _count; i++) {
        _lines[i].y = h;
        h += _lines[i].h;
        w = MAX(w, _lines[i].w);
    }
    if (_count) baseline = _lines[0].base;
}

/* ---- drawing ---- */

/* The part of a line that `chars` covers, or an empty rectangle. */
- (NSRect)part:(const Line *)l of:(NSRange)chars {
    NSRange r = NSIntersectionRange(chars, l->chars);
    if (!r.length) return NSZeroRect;
    NSRange g = [_manager glyphRangeForCharacterRange:r actualCharacterRange:NULL];
    NSRect b = [_manager boundingRectForGlyphRange:NSIntersectionRange(g, l->glyphs) inTextContainer:_container];
    return NSMakeRect(l->x + b.origin.x - l->from_x, l->y, b.size.width, l->h);
}

/* The line at the height `y`, the first or the last beyond the ends. */
- (NSUInteger)lineAt:(double)y {
    NSUInteger lo = 0, hi = _count ? _count - 1 : 0;
    while (lo < hi) {
        NSUInteger mid = (lo + hi + 1) / 2;
        if (y >= _lines[mid].y) lo = mid; else hi = mid - 1;
    }
    return lo;
}

- (void)drawAt:(NSPoint)p selected:(NSRange)range in:(NSRect)part {
    for (NSUInteger i = [self lineAt:NSMinY(part) - p.y - _overhang]; i < _count; i++) {
        const Line *l = &_lines[i];
        if (p.y + l->y - _overhang > NSMaxY(part)) break;
        if (!l->glyphs.length) continue;
        [_store enumerateAttribute:BACK inRange:l->chars options:0 usingBlock:^(NSNumber *back, NSRange r, BOOL *stop) {
            (void)stop;
            if (!back) return;
            NSFont *f = [self->_store attribute:NSFontAttributeName atIndex:r.location effectiveRange:NULL];
            NSRect b = [self part:l of:r];
            [bn_ns_color(back.unsignedIntValue) set];
            NSRectFillUsingOperation(NSMakeRect(p.x + b.origin.x, p.y + l->y + l->base - f.ascender, b.size.width, f.ascender - f.descender), NSCompositingOperationSourceOver);
        }];
        NSRect s = [self part:l of:range];
        if (s.size.width > 0) {
            [NSColor.selectedTextBackgroundColor set];
            NSRectFillUsingOperation(NSOffsetRect(s, p.x, p.y), NSCompositingOperationSourceOver);
        }
        [_manager drawGlyphsForGlyphRange:l->glyphs atPoint:NSMakePoint(p.x + l->x - l->from_x, p.y + l->y + l->base - l->from_base)];
    }
}

- (NSUInteger)indexAt:(NSPoint)p {
    if (!_store.length || !_count) return 0;
    if (p.y < 0) return 0;
    NSUInteger i = [self lineAt:p.y];
    const Line *l = &_lines[i];
    if (p.y > l->y + l->h) return _store.length;
    if (!l->glyphs.length) return l->chars.location;
    NSRect f = [_manager lineFragmentRectForGlyphAtIndex:l->glyphs.location effectiveRange:NULL];
    CGFloat part = 0;
    NSUInteger g = [_manager glyphIndexForPoint:NSMakePoint(p.x - l->x + l->from_x, NSMidY(f)) inTextContainer:_container fractionOfDistanceThroughGlyph:&part];
    NSUInteger at = [_manager characterIndexForGlyphAtIndex:g];
    if (part > 0.5 && at < _store.length) at = NSMaxRange([_store.string rangeOfComposedCharacterSequenceAtIndex:at]);
    /* Behind the last letter of a line, not at the start of the next. */
    NSUInteger end = NSMaxRange(l->chars);
    if (at >= end && end > l->chars.location && i + 1 < _count) at = end - 1;
    return at;
}

- (NSString *)linkAt:(NSPoint)p {
    if (!has_links || !_count) return nil;
    const Line *l = &_lines[[self lineAt:p.y]];
    __block NSString *found = nil;
    [_store enumerateAttribute:LINK inRange:l->chars options:0 usingBlock:^(NSString *link, NSRange r, BOOL *stop) {
        if (link && NSPointInRect(p, [self part:l of:r])) { found = link; *stop = YES; }
    }];
    return found;
}

- (void)eachPart:(void (^)(NSString *link, NSString *words, NSRange range))use {
    /* An ellipsis takes the place of what was cut and belongs to none of the parts. */
    NSRange here = NSMakeRange(0, cut && _store.length ? _store.length - 1 : _store.length);
    [_all enumerateAttribute:LINK inRange:NSMakeRange(0, _all.length) options:0 usingBlock:^(NSString *link, NSRange r, BOOL *stop) {
        (void)stop;
        use(link, [self->_all.string substringWithRange:r], NSIntersectionRange(r, here));
    }];
}

- (void)eachLink:(void (^)(NSString *link, NSString *words))use {
    if (!has_links) return;
    [self eachPart:^(NSString *link, NSString *words, NSRange r) { (void)r; if (link) use(link, words); }];
}

- (NSRect)boxOf:(NSRange)range {
    NSRect all = NSZeroRect;
    for (NSUInteger i = 0; i < _count; i++) all = NSUnionRect(all, [self part:&_lines[i] of:range]);
    return all;
}

- (NSRange)wordAt:(NSUInteger)i clicks:(NSInteger)clicks {
    if (!_store.length || clicks < 2) return NSMakeRange(i, 0);
    i = MIN(i, _store.length - 1);
    return clicks == 2 ? [_store doubleClickAtIndex:i] : [_store.string paragraphRangeForRange:NSMakeRange(i, 0)];
}

/* The line that a caret before the letter at `at` stands in. */
- (NSUInteger)lineOf:(NSUInteger)at {
    NSUInteger i = _count ? _count - 1 : 0;
    while (i > 0 && _lines[i].chars.location > at) i--;
    return i;
}

/* How far across a caret before the letter at `at` stands. */
- (double)acrossOf:(NSUInteger)at line:(const Line *)l {
    BOOL rtl = [self rightToLeft:l->chars.location], last = at >= NSMaxRange(l->chars);
    if (!l->chars.length) return l->x;
    NSRect r = [self part:l of:NSMakeRange(last ? NSMaxRange(l->chars) - 1 : at, 1)];
    return rtl != last ? NSMaxX(r) : NSMinX(r);
}

/* The end of a line is before the break, or before the space at which it was broken. */
- (NSUInteger)endOf:(const Line *)l {
    NSUInteger end = NSMaxRange(l->chars);
    BOOL last = l == &_lines[_count - 1];
    while (end > l->chars.location && [(last ? NSCharacterSet.newlineCharacterSet : NSCharacterSet.whitespaceAndNewlineCharacterSet) characterIsMember:[_store.string characterAtIndex:end - 1]]) end--;
    return end;
}

/* A very narrow line may break inside of a letter that is made of several. */
static NSUInteger whole_letters(NSString *s, NSUInteger at, BOOL back) {
    if (at >= s.length) return s.length;
    NSRange r = [s rangeOfComposedCharacterSequenceAtIndex:at];
    return back || r.location == at ? r.location : NSMaxRange(r);
}

- (NSUInteger)from:(NSUInteger)at by:(BnStep)step back:(BOOL)back across:(double *)x {
    NSString *s = _store.string;
    NSUInteger n = s.length;
    at = MIN(at, n);
    if (!n || !_count) return 0;
    double from = *x;
    *x = -1;
    switch (step) {
    case BN_BY_LETTER:
        if (back) return at ? [s rangeOfComposedCharacterSequenceAtIndex:at - 1].location : 0;
        return at < n ? NSMaxRange([s rangeOfComposedCharacterSequenceAtIndex:at]) : n;
    case BN_BY_WORD: {
        /* To the start of a word, or to the end of one. */
        if (back) {
            while (at > 0 && !in_word([s characterAtIndex:at - 1])) at--;
            return at ? [_store doubleClickAtIndex:at - 1].location : 0;
        }
        while (at < n && !in_word([s characterAtIndex:at])) at++;
        return at < n ? NSMaxRange([_store doubleClickAtIndex:at]) : n;
    }
    case BN_BY_LINE_END: {
        const Line *l = &_lines[[self lineOf:at]];
        return whole_letters(s, back ? l->chars.location : [self endOf:l], back);
    }
    case BN_BY_LINE: {
        NSUInteger i = [self lineOf:at];
        if (from < 0) from = [self acrossOf:at line:&_lines[i]];
        *x = from;
        if (back ? i == 0 : i + 1 >= _count) return back ? 0 : n;
        const Line *l = &_lines[back ? i - 1 : i + 1];
        return whole_letters(s, [self indexAt:NSMakePoint(from, l->y + l->h / 2)], back);
    }
    case BN_BY_PARAGRAPH: {
        if (back ? at == 0 : at == n) return at;
        NSRange p = [s paragraphRangeForRange:NSMakeRange(back ? at - 1 : at, 0)];
        if (back) return p.location;
        NSUInteger end = NSMaxRange(p);
        while (end > p.location && [NSCharacterSet.newlineCharacterSet characterIsMember:[s characterAtIndex:end - 1]]) end--;
        /* From the end of one to that of the next. */
        return end > at ? end : NSMaxRange(p) >= n ? n : [self from:NSMaxRange(p) by:step back:NO across:x];
    }
    default: return back ? 0 : n;
    }
}
@end

void bn_with_appkit(CGContextRef c, void (^draw)(void)) {
#ifdef GNUSTEP
    bn_gnustep_with_context(c, draw);
#else
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:YES];
    draw();
    [NSGraphicsContext restoreGraphicsState];
#endif
}

/* ---- measuring ---- */

void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    if (cap < 3) return;
    @autoreleasepool {
        BnIn in = {bytes, bytes + len, 0};
        double mw = 0, mh = 0, baseline = 0, width = w >= 0 ? w : room_w;
        if (kind == BN_KIND_TEXT) {
            BNText *t = [[BNText alloc] initWithText:&in];
            [t layOut:width slack:0];
            mw = ceil(!t->head.wrap && width >= 0 ? MIN(t->w, width) : t->w);
            mh = ceil(t->h);
            baseline = t->baseline;
        } else if (kind == BN_KIND_INPUT) {
            BnField f = bn_field(&in);
            NSString *s = bn_string(f.text);
            BNText *t = [[BNText alloc] initWithString:f.multiline && s.length ? s : @"X" style:f.style align:0];
            [t layOut:f.multiline ? width : -1 slack:0];
            mw = 160;
            mh = ceil(t->h);
            baseline = t->baseline;
        } else if (kind == BN_KIND_IMAGE) {
            BnImage i = bn_image(&in);
            CGImageRef image = bn_load_image(bn_string(i.uri));
            double density = i.density > 0 ? i.density : 1;
            mw = (double)CGImageGetWidth(image) / density;
            mh = (double)CGImageGetHeight(image) / density;
            if (w >= 0 && h < 0 && mw > 0) mh = mh * w / mw;
            else if (h >= 0 && w < 0 && mh > 0) mw = mw * h / mh;
        } else if (kind == BN_KIND_CONTROL) {
            bn_measure_control(bn_control(&in), &mw, &mh, &baseline);
        }
        out[0] = w >= 0 ? w : mw;
        out[1] = h >= 0 ? h : mh;
        out[2] = baseline;
    }
}
