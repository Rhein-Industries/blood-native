/* Checks of the AppKit host: drawings, point by point, in a picture of 40 by 40. The context counts
 * upwards as every one of Core Graphics does, and appkit_canvas.m has to turn it. */
#import "appkit_checks.h"
#include <math.h>
#include <stdio.h>

enum { SIDE = 40 };
static uint32_t paper[SIDE][SIDE];
static uint32_t steps;

static void op(int code) { u8(code); steps++; }
static void begin_drawing(void) { used = 0; steps = 0; u32(0); }

/* Draws what `wire` holds on new paper. The bytes have to be read to their end, not less nor more. */
static BOOL painted(void) {
    memset(paper, 0, sizeof paper);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(paper, SIDE, SIDE, 8, sizeof *paper, space, (uint32_t)kCGImageAlphaPremultipliedFirst | (uint32_t)kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(space);
    CGContextTranslateCTM(c, 0, SIDE);
    CGContextScaleCTM(c, 1, -1);
    BnIn in = {wire, wire + used, 0};
    @autoreleasepool { bn_canvas_paint(c, &in, NSColor.blackColor, YES); }
    CGContextRelease(c);
    return !in.bad && in.p == in.end;
}
static BOOL draw_it(void) { memcpy(wire, &steps, 4); return painted(); }

/* Red, green, blue and alpha, as the wire has them. The colors are already dimmed by the alpha. */
static uint32_t at(int x, int y) { return paper[y][x] << 8 | paper[y][x] >> 24; }
static BOOL about(uint32_t c, uint32_t want) {
    for (int i = 0; i < 32; i += 8) if (abs((int)(c >> i & 255) - (int)(want >> i & 255)) > 3) return NO;
    return YES;
}

static void points(int code, int n, const float *x) { op(code); for (int i = 0; i < n; i++) f32(x[i]); }
#define P(code, ...) points(code, sizeof((float[]){__VA_ARGS__}) / 4, (float[]){__VA_ARGS__})
static void fill_with(uint32_t c) { op(14); u8(0); u32(c); }
static void stroke_with(uint32_t c, float width) { op(15); u8(0); u32(c); P(16, width); }
static void fill(int rule) { op(8); u8(rule); }

static const uint32_t RED = 0xff0000ff, BLUE = 0x0000ffff;

static void lines(void) {
    begin_drawing();
    stroke_with(RED, 4);
    op(7); P(40, 8, 20); P(41, 32, 20); op(9);
    CHECK(draw_it()); CHECK(at(20, 19) == RED); CHECK(at(20, 23) == 0); CHECK(at(6, 20) == 0);
    begin_drawing(); /* round ends */
    stroke_with(RED, 6);
    op(17); u8(1); op(18); u8(1);
    op(7); P(40, 8, 20); P(41, 32, 20); op(9);
    CHECK(draw_it()); CHECK(at(6, 20) == RED); CHECK(at(3, 20) == 0);
    begin_drawing(); /* dashes */
    stroke_with(RED, 4);
    op(20); f32(0); u16(2); f32(8); f32(6);
    op(7); P(40, 4, 20); P(41, 36, 20); op(9);
    CHECK(draw_it()); CHECK(at(8, 20) == RED); CHECK(at(15, 20) == 0); CHECK(at(22, 20) == RED); CHECK(at(29, 20) == 0);
    begin_drawing(); /* more dashes than anybody can see */
    stroke_with(RED, 4);
    op(20); f32(0); u16(2); f32(1e-6); f32(1e-6);
    op(7); P(40, 4, 20); P(41, 36, 20); op(9);
    CHECK(draw_it()); CHECK(at(20, 20) == RED);
    begin_drawing(); /* a width that a canvas does not take leaves the last one */
    stroke_with(RED, 4);
    P(16, 0); P(16, -1); P(12, 8, 8, 24, 24);
    CHECK(draw_it()); CHECK(at(20, 7) == RED); CHECK(at(20, 9) == RED); CHECK(at(20, 11) == 0);
}

static void fills(void) {
    begin_drawing(); /* a faint area, and none after it */
    P(21, 0.5f); fill_with(RED); P(11, 5, 5, 20, 20);
    P(21, 1); fill_with(BLUE); P(11, 28, 28, 8, 8);
    CHECK(draw_it()); CHECK(about(at(10, 10), 0x80000080)); CHECK(at(30, 30) == BLUE); CHECK(at(26, 26) == 0);
    begin_drawing(); /* a faint eraser takes away half */
    fill_with(RED); P(11, 0, 0, 40, 40);
    op(22); u8(6); P(21, 0.5f); P(11, 0, 0, 20, 40);
    CHECK(draw_it()); CHECK(about(at(10, 10), 0x80000080)); CHECK(at(30, 10) == RED);
    begin_drawing();
    fill_with(RED); P(11, 0, 0, 40, 40); P(13, 10, 10, 10, 10);
    CHECK(draw_it()); CHECK(at(15, 15) == 0); CHECK(at(5, 5) == RED);
    for (int rule = 0; rule < 2; rule++) {
        begin_drawing(); /* an area in an area, or a hole */
        fill_with(RED);
        op(7); P(47, 5, 5, 30, 30); P(47, 15, 15, 10, 10); fill(rule);
        CHECK(draw_it()); CHECK(at(8, 8) == RED); CHECK(at(20, 20) == (rule ? 0 : RED));
    }
    begin_drawing(); /* from one color to the other */
    op(14); u8(1); f32(0); f32(0); f32(40); f32(0); u16(2); u32(RED); f32(0); u32(BLUE); f32(1);
    P(11, 0, 0, 40, 40);
    CHECK(draw_it()); CHECK(at(1, 20) >> 24 > 230); CHECK((at(38, 20) >> 8 & 255) > 230); CHECK(about(at(19, 20), 0x82007dff));
    begin_drawing(); /* around a point, clockwise from the right */
    op(14); u8(3); f32(0); f32(0.5f); f32(0.5f); u16(2); u32(RED); f32(0); u32(BLUE); f32(1);
    P(4, 40, 40); P(11, 0, 0, 1, 1);
    CHECK(draw_it()); CHECK(at(38, 22) >> 24 > 240); CHECK(about(at(19, 1), 0x4000bfff)); CHECK((at(38, 17) >> 8 & 255) > 240);
    begin_drawing(); /* a shadow falls to the right and down */
    op(23); f32(10); f32(10); f32(0); u32(0x00000080);
    fill_with(RED); P(11, 5, 5, 15, 15);
    CHECK(draw_it()); CHECK(at(10, 10) == RED); CHECK(about(at(25, 25), 0x80)); CHECK(at(35, 35) == 0); CHECK(at(25, 2) == 0);
    begin_drawing(); /* so does that of a gradient, which is drawn through a clip */
    op(23); f32(10); f32(10); f32(0); u32(0x000000ff);
    op(14); u8(1); f32(0); f32(0); f32(40); f32(0); u16(2); u32(RED); f32(0); u32(RED); f32(1);
    P(11, 5, 5, 15, 15);
    CHECK(draw_it()); CHECK(at(10, 10) == RED);
#ifndef GNUSTEP
    CHECK(at(25, 25) == 0xff); /* the layers for transparency there cast none */
#endif
}

static void shapes(void) {
    begin_drawing(); /* more than a turn is a circle */
    fill_with(RED);
    op(7); P(44, 20, 20, 15, 0, 20); u8(0); fill(0);
    CHECK(draw_it()); CHECK(at(20, 20) == RED); CHECK(at(20, 6) == RED); CHECK(at(8, 8) == 0);
    begin_drawing(); /* half a one, against the clock */
    fill_with(RED);
    op(7); P(44, 20, 20, 15, 0, (float)M_PI); u8(1); fill(0);
    CHECK(draw_it()); CHECK(at(20, 10) == RED); CHECK(at(20, 30) == 0);
    begin_drawing(); /* a turned ellipse */
    fill_with(RED);
    op(7); P(46, 20, 20, 18, 6, (float)M_PI / 2, 0, 7); u8(0); fill(0);
    CHECK(draw_it()); CHECK(at(20, 5) == RED); CHECK(at(5, 20) == 0);
    begin_drawing(); /* one round corner */
    fill_with(RED);
    op(7); P(48, 0, 0, 40, 40, 20, 0, 0, 0); fill(0);
    CHECK(draw_it()); CHECK(at(2, 2) == 0); CHECK(at(37, 2) == RED); CHECK(at(37, 37) == RED); CHECK(at(2, 37) == RED);
    begin_drawing(); /* the same from the right to the left */
    fill_with(RED);
    op(7); P(48, 40, 0, -40, 40, 20, 0, 0, 0); fill(0);
    CHECK(draw_it()); CHECK(at(37, 2) == 0); CHECK(at(2, 2) == RED); CHECK(at(2, 37) == RED);
    begin_drawing(); /* a line around a corner */
    stroke_with(RED, 4);
    op(7); P(40, 0, 4); P(45, 36, 4, 36, 40, 20); P(41, 36, 40); op(9);
    CHECK(draw_it()); CHECK(at(8, 4) == RED); CHECK(at(30, 10) == RED); CHECK(at(36, 4) == 0); CHECK(at(36, 34) == RED);
    begin_drawing(); /* curves */
    stroke_with(RED, 3);
    op(7); P(40, 2, 2); P(42, 38, 2, 38, 38); op(9);
    op(7); P(40, 2, 38); P(43, 2, 38, 2, 38, 18, 22); op(49); op(9);
    CHECK(draw_it()); CHECK(at(29, 11) == RED); CHECK(at(20, 20) == 0); CHECK(at(10, 30) == RED);
}

static void values_out_of_range(void) {
    begin_drawing(); /* and so does an opacity below none or above all */
    P(21, 0.5f); P(21, 1.5f); P(21, -1); fill_with(RED); P(11, 5, 5, 20, 20);
    CHECK(draw_it()); CHECK(about(at(10, 10), 0x80000080));
}

static void rounded_boxes(void) {
    begin_drawing(); /* radii that fit on their sides stay, however much of the height they take */
    fill_with(RED);
    op(7); P(48, 0, 0, 40, 10, 8, 8, 0, 0); fill(0);
    CHECK(draw_it()); CHECK(at(1, 1) == 0); CHECK(at(38, 1) == 0); CHECK(at(0, 9) == RED); CHECK(at(39, 9) == RED); CHECK(at(20, 1) == RED);
    begin_drawing(); /* one large corner may take more than half of a side */
    fill_with(RED);
    op(7); P(48, 0, 0, 40, 40, 30, 0, 0, 0); fill(0);
    CHECK(draw_it()); CHECK(at(6, 6) == 0); CHECK(at(12, 12) == RED); CHECK(at(38, 1) == RED);
    begin_drawing(); /* two that overlap are scaled alike: to 30 and 10 */
    fill_with(RED);
    op(7); P(48, 0, 0, 40, 40, 60, 20, 0, 0); fill(0);
    CHECK(draw_it()); CHECK(at(6, 6) == 0); CHECK(at(38, 1) == 0); CHECK(at(30, 2) == RED); CHECK(at(2, 37) == RED);
}

static void states(void) {
    begin_drawing(); /* what was saved comes back */
    fill_with(RED);
    op(1); fill_with(BLUE); P(3, 20, 0); P(4, 2, 2); P(11, 0, 0, 5, 5); op(2); op(2);
    P(11, 0, 30, 5, 5);
    CHECK(draw_it()); CHECK(at(29, 9) == BLUE); CHECK(at(31, 9) == 0); CHECK(at(2, 32) == RED); CHECK(at(2, 2) == 0);
    begin_drawing(); /* a matrix */
    fill_with(RED);
    P(6, 0, 1, -1, 0, 40, 0); P(11, 0, 0, 10, 20);
    CHECK(draw_it()); CHECK(at(30, 5) == RED); CHECK(at(5, 5) == 0); CHECK(at(30, 15) == 0);
    begin_drawing(); /* a clip ends with what was saved */
    fill_with(RED);
    op(1); op(7); P(47, 0, 0, 20, 40); op(10); u8(0); P(11, 0, 0, 40, 20); op(2);
    P(11, 30, 30, 5, 5);
    CHECK(draw_it()); CHECK(at(10, 10) == RED); CHECK(at(30, 10) == 0); CHECK(at(32, 32) == RED);
    begin_drawing(); /* what draws at once leaves the path that is being made alone */
    fill_with(RED);
    op(7); P(47, 0, 0, 10, 10);
    P(11, 30, 0, 5, 5);
    P(27, 0, 0, 1, 1, 15, 15, 10, 10); str(RED_DOT);
    op(26); f32(0); f32(30); f32(0); u8(0); str("i");
    fill_with(BLUE); fill(0);
    CHECK(draw_it()); CHECK(at(5, 5) == BLUE); CHECK(at(32, 2) == RED); CHECK(at(20, 20) != 0); CHECK(at(20, 20) != BLUE); CHECK(at(12, 12) == 0);
    begin_drawing(); /* what is made flat or out of all proportion is not seen, and nothing after it suffers */
    fill_with(RED);
    op(1); P(4, 0, 1); P(11, 0, 0, 40, 40); op(2);
    op(1); P(4, 1e30f, 1e30f); P(11, 0, 0, 40, 40); op(7); P(47, 0, 0, 40, 40); fill(0); op(2);
    op(7); P(47, 5, 5, 5, 5); fill(0);
    CHECK(draw_it()); CHECK(at(20, 20) == 0); CHECK(at(7, 7) == RED);
}

static void writing(void) {
    int left = 0, right = 0, high = 0;
    begin_drawing();
    op(24); u32(RED); f32(14); u16(700); u8(0); f32(0); f32(0); u8(0); u8(0); u32(0); str("");
    fill_with(RED);
    op(25); u8(2); u8(1);
    op(26); f32(20); f32(5); f32(0); u8(0); str("mm");
    CHECK(draw_it());
    for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) if (at(x, y) & 255) { if (x < 20) left++; else right++; if (y < 5) high++; }
    /* It ends where it should, and hangs from there. */
    CHECK(left > 30); CHECK(right < 5); CHECK(high == 0);
}

const Check canvas_checks[] = {
    {"drawn lines", lines}, {"drawn areas", fills}, {"drawn shapes", shapes}, {"the state of a drawing", states}, {"drawn letters", writing},
    {"values a canvas does not take", values_out_of_range}, {"rounded boxes", rounded_boxes}, {NULL, NULL}};
