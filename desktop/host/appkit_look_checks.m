/* Checks of the AppKit host: pictures. What the layers of a view show, point by point: shadows
 * outside and inside, outline, borders, gradients, corners and images. The page is white. */
#import "appkit_checks.h"
#include <math.h>

enum { GRADIENTS = 2, RADIUS = 4, BORDER = 8, SHADOWS = 16, OUTLINE = 32 };
static const uint32_t WHITE = 0xffffff, RED = 0xff0000, BLUE = 0x0000ff;

/* 40 by 20 points, the left half red and the right half blue. */
#define FLAG "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACgAAAAUCAYAAAD/Rn+7AAAALElEQVR42u3OsQ0AAAzCMP5/mj7BVHnIGjlNumy8awABAQEBAQEBAQEBPwMPbG46G0q0eUoAAAAASUVORK5CYII="

static void shadow(double x, double y, double blur, double spread, uint32_t color, BOOL inset) { f32(x); f32(y); f32(blur); f32(spread); u32(color); u8(inset); }

/* Outside of a box, moved to the right and down, and nothing of it behind a box that can be seen
 * through. */
static void shadows(void) {
    make(2, 1, 0, 0, 40, 40, 60, 60); look(2, COLOR | SHADOWS); u32(0xffffffff); u16(1); shadow(10, 10, 0, 0, 0x0000ffff, NO);
    make(3, 1, 2, 0, 160, 40, 60, 60); look(3, SHADOWS); u16(1); shadow(0, 0, 0, 5, 0xff0000ff, NO);
    make(4, 1, 3, 0, 280, 40, 60, 60); look(4, COLOR | SHADOWS); u32(0xffffffff); u16(1); shadow(0, 0, 20, 0, 0x000000ff, NO);
    make(5, 1, 4, 0, 40, 160, 60, 60); look(5, COLOR | SHADOWS); u32(0xffffffff); u16(2); shadow(0, 0, 0, 4, 0xff0000ff, NO); shadow(0, 0, 0, 8, 0x0000ffff, NO);
    make(6, 1, 5, 0, 160, 160, 60, 60); look(6, COLOR | RADIUS | SHADOWS); u32(0xffffffff); for (int i = 0; i < 4; i++) f32(30); u16(1); shadow(0, 0, 0, 10, 0x0000ffff, NO);
    apply(); run(100);
    CHECK(pixel(105, 70) == BLUE); CHECK(pixel(70, 105) == BLUE); CHECK(pixel(70, 70) == WHITE); CHECK(pixel(35, 70) == WHITE); CHECK(pixel(105, 45) == WHITE);
    CHECK(pixel(157, 70) == RED); CHECK(pixel(223, 70) == RED); CHECK(pixel(190, 70) == WHITE); CHECK(pixel(152, 70) == WHITE);
    /* A soft one is half as strong at the edge and gone at twice that distance. */
    int edge = 255 - (int)(pixel(341, 70) & 0xff), away = 255 - (int)(pixel(350, 70) & 0xff);
    CHECK(edge > 90); CHECK(edge < 140); CHECK(away > 2); CHECK(away < edge / 2); CHECK(near(pixel(366, 70), WHITE, 3)); CHECK(pixel(310, 70) == WHITE);
    /* The first one lies on top. */
    CHECK(pixel(38, 190) == RED); CHECK(pixel(34, 190) == BLUE); CHECK(pixel(30, 190) == WHITE);
    /* It is as round as the box, and larger. */
    CHECK(pixel(155, 190) == BLUE); CHECK(pixel(190, 154) == BLUE); CHECK(pixel(156, 156) == WHITE); CHECK(pixel(190, 190) == WHITE);
}

static void inset_shadows(void) {
    make(2, 1, 0, 0, 40, 40, 60, 60); look(2, COLOR | SHADOWS); u32(0xffffffff); u16(1); shadow(10, 0, 0, 0, 0x0000ffff, YES);
    make(3, 1, 2, 0, 160, 40, 60, 60); look(3, COLOR | BORDER | SHADOWS); u32(0xddddddff);
    u8(BN_LINE_SOLID); for (int i = 0; i < 4; i++) f32(5); for (int i = 0; i < 4; i++) u32(0x00ff00ff);
    u16(1); shadow(0, 0, 0, 5, 0xff0000ff, YES);
    make(4, 1, 3, 0, 280, 40, 60, 60); look(4, COLOR | SHADOWS); u32(0xffffffff); u16(1); shadow(0, 0, 10, 0, 0x000000ff, YES);
    apply(); run(100);
    CHECK(pixel(45, 70) == BLUE); CHECK(pixel(55, 70) == WHITE); CHECK(pixel(95, 70) == WHITE); CHECK(pixel(35, 70) == WHITE);
    /* It begins inside of the border. */
    CHECK(pixel(162, 70) == 0x00ff00); CHECK(pixel(167, 70) == RED); CHECK(pixel(190, 70) == 0xdddddd); CHECK(pixel(190, 92) == RED);
    int edge = 255 - (int)(pixel(281, 70) & 0xff);
    CHECK(edge > 70); CHECK(edge < 140); CHECK(near(pixel(310, 70), WHITE, 2)); CHECK(pixel(277, 70) == WHITE);
}

static void borders_and_outlines(void) {
    make(2, 1, 0, 0, 40, 40, 60, 60); look(2, COLOR | OUTLINE); u32(0xddddddff); u8(BN_LINE_SOLID); f32(3); f32(4); u32(0x0000ffff);
    make(3, 1, 2, 0, 160, 40, 60, 60); look(3, COLOR | BORDER); u32(0xddddddff); u8(BN_LINE_SOLID); f32(2); f32(4); f32(6); f32(8); u32(0xff0000ff); u32(0x00ff00ff); u32(0x0000ffff); u32(0x000000ff);
    make(4, 1, 3, 0, 280, 40, 60, 60); look(4, COLOR | RADIUS | BORDER); u32(0xddddddff); for (int i = 0; i < 4; i++) f32(20); u8(BN_LINE_SOLID); for (int i = 0; i < 4; i++) f32(4); for (int i = 0; i < 4; i++) u32(0xff0000ff);
    make(5, 1, 4, 0, 40, 160, 100, 60); look(5, BORDER); u8(BN_LINE_DASHED); for (int i = 0; i < 4; i++) f32(i ? 0 : 6); for (int i = 0; i < 4; i++) u32(0x000000ff);
    /* The outline lies over what is in the view and is not cut by it. */
    make(6, 1, 5, 0, 200, 160, 60, 60); look(6, OUTLINE | CLIP); u8(BN_LINE_SOLID); f32(4); f32(-2); u32(0xff0000ff);
    make(7, 6, 0, 0, 0, 0, 60, 60); look(7, COLOR); u32(0x0000ffff);
    apply(); run(100);
    CHECK(pixel(34, 70) == BLUE); CHECK(pixel(38, 70) == WHITE); CHECK(pixel(32, 70) == WHITE); CHECK(pixel(70, 34) == BLUE); CHECK(pixel(45, 70) == 0xdddddd);
    CHECK(pixel(190, 40) == RED); CHECK(pixel(217, 70) == 0x00ff00); CHECK(pixel(190, 96) == BLUE); CHECK(pixel(163, 70) == 0); CHECK(pixel(190, 70) == 0xdddddd); CHECK(pixel(170, 70) == 0xdddddd);
    CHECK(pixel(310, 41) == RED); CHECK(pixel(281, 41) == WHITE); CHECK(near(pixel(287, 47), RED, 90)); CHECK(pixel(310, 70) == 0xdddddd);
    int inked = 0, turns = 0, was = -1;
    for (int x = 42; x < 138; x++) { int k = pixel(x, 162) < 0x808080; inked += k; turns += k != was; was = k; }
    CHECK(inked > 30); CHECK(inked < 80); CHECK(turns > 6);
    CHECK(pixel(199, 190) == RED); CHECK(pixel(200, 190) == RED); CHECK(pixel(230, 190) == BLUE); CHECK(pixel(196, 190) == WHITE);
}

static void gradient(int kind, double angle, double x, double y, BOOL again) { u8(kind); f32(angle); f32(x); f32(y); u8(again); }
static void two_stops(uint32_t a, uint32_t b, double end) { u16(2); u32(a); f32(0); u32(b); f32(end); }

static void gradients(void) {
    /* From the left, from the top, from a corner. */
    make(2, 1, 0, 0, 20, 20, 100, 60); look(2, GRADIENTS); u16(1); gradient(0, 90, 0, 0, NO); two_stops(0xff0000ff, 0x0000ffff, 1);
    make(3, 1, 2, 0, 140, 20, 100, 60); look(3, GRADIENTS); u16(1); gradient(0, 180, 0, 0, NO); two_stops(0xff0000ff, 0x0000ffff, 1);
    /* Again and again in stripes, over a color that shows through. */
    make(4, 1, 3, 0, 260, 20, 100, 60); look(4, COLOR | GRADIENTS); u32(0xddddddff); u16(1); gradient(0, 90, 0, 0, YES); u16(4); u32(0xff0000ff); f32(0); u32(0xff0000ff); f32(0.1); u32(0x00000000); f32(0.1); u32(0x00000000); f32(0.2);
    make(5, 1, 4, 0, 20, 120, 100, 100); look(5, GRADIENTS); u16(1); gradient(1, 0, 0.5, 0.5, NO); two_stops(0xff0000ff, 0x0000ffff, 1);
    make(6, 1, 5, 0, 140, 120, 100, 100); look(6, GRADIENTS); u16(1); gradient(2, 0, 0.5, 0.5, NO); u16(4); u32(0xff0000ff); f32(0); u32(0xff0000ff); f32(0.5); u32(0x0000ffff); f32(0.5); u32(0x0000ffff); f32(1);
    make(7, 1, 6, 0, 260, 120, 100, 100); look(7, GRADIENTS | RADIUS); u16(1); gradient(0, 90, 0, 0, NO); two_stops(0xff0000ff, 0xff0000ff, 1); for (int i = 0; i < 4; i++) f32(50);
    apply(); run(100);
    CHECK(near(pixel(21, 50), RED, 8)); CHECK(near(pixel(118, 50), BLUE, 8)); CHECK(near(pixel(69, 50), 0x800080, 8)); CHECK(pixel(69, 21) == pixel(69, 78));
    CHECK(near(pixel(190, 21), RED, 8)); CHECK(near(pixel(190, 78), BLUE, 8)); CHECK(near(pixel(190, 49), 0x800080, 8));
    CHECK(pixel(265, 50) == RED); CHECK(pixel(275, 50) == 0xdddddd); CHECK(pixel(285, 50) == RED); CHECK(pixel(355, 50) == 0xdddddd);
    CHECK(near(pixel(70, 170), RED, 12)); CHECK((pixel(70, 122) & 0xff) > 150); CHECK(near(pixel(21, 121), BLUE, 12));
    CHECK((pixel(70, 145) & 0xff) > (pixel(70, 160) & 0xff)); CHECK(near(pixel(45, 170), pixel(95, 170), 6));
    /* Around the middle, from the top and with the clock. */
    CHECK(near(pixel(215, 150), RED, 4)); CHECK(near(pixel(165, 190), BLUE, 4));
    CHECK(pixel(262, 122) == WHITE); CHECK(pixel(310, 170) == RED);
}

static void flag(uint64_t id, int fit, uint32_t tint) { content(id); u8(fit); u32(tint); f32(1); str(FLAG); close_content(); }

static void images(void) {
    for (int fit = 0; fit < 5; fit++) {
        make(2 + (uint64_t)fit, 1, fit ? 1 + (uint64_t)fit : 0, BN_KIND_IMAGE, 10 + (float)fit * 75, 10, 60, 60);
        flag(2 + (uint64_t)fit, fit, 0);
    }
    make(10, 1, 6, BN_KIND_IMAGE, 10, 100, 60, 30); flag(10, BN_FIT_FILL, 0x00ff00ff);
    make(11, 1, 10, BN_KIND_IMAGE, 100, 100, 60, 30); look(11, RADIUS | CLIP); for (int i = 0; i < 4; i++) f32(15); flag(11, BN_FIT_FILL, 0);
    make(12, 1, 11, BN_KIND_IMAGE, 200, 100, 60, 60); look(12, TRANSFORM); transform(0, 0, 1, 1, 90, 0.5); flag(12, BN_FIT_CONTAIN, 0);
    apply(); run(100);
    /* Whole: 60 by 30 in the middle. */
    CHECK(pixel(12, 40) == RED); CHECK(pixel(67, 40) == BLUE); CHECK(pixel(40, 20) == WHITE);
    /* Filled, with the sides cut off. */
    CHECK(pixel(87, 12) == RED); CHECK(pixel(143, 67) == BLUE); CHECK(pixel(82, 40) == WHITE); CHECK(pixel(148, 40) == WHITE);
    /* Pulled to the size. */
    CHECK(pixel(162, 12) == RED); CHECK(pixel(217, 67) == BLUE);
    /* As it is, and no larger than it is. */
    for (int k = 3; k < 5; k++) { int x = 10 + 75 * k; CHECK(pixel(x + 12, 40) == RED); CHECK(pixel(x + 48, 40) == BLUE); CHECK(pixel(x + 5, 40) == WHITE); CHECK(pixel(x + 30, 27) == WHITE); }
    CHECK(near(pixel(15, 115), 0x00ff00, 1)); CHECK(near(pixel(65, 115), 0x00ff00, 1));
    CHECK(pixel(101, 101) == WHITE); CHECK(pixel(104, 115) == RED);
    /* Turned to the right the left side is on top. */
    CHECK(pixel(230, 105) == RED); CHECK(pixel(230, 155) == BLUE); CHECK(pixel(205, 130) == WHITE);
}

const Check look_checks[] = {{"shadows", shadows}, {"inset shadows", inset_shadows}, {"borders and outlines", borders_and_outlines}, {"gradients", gradients}, {"images", images}, {NULL, NULL}};
