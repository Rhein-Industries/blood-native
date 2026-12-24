/* Checks how several displays share their points, each with a scale of its own, as no single one here can show it. */
#include "../../system/host/windows_window.c"
#include <stdio.h>

typedef struct { RECT whole; double scale, x, y; } Want; /* the first is the main one */
static int wrong;

static void arranged(const char *name, int count, const Want *want) {
    Screens s = {.count = count};
    char got[300] = "";
    BOOL ok = TRUE;
    /* Windows names them in any order. */
    for (int i = 0; i < count; i++) s.all[count - 1 - i] = (Screen){.whole = want[i].whole, .work = want[i].whole, .scale = want[i].scale, .main = i == 0};
    arrange(&s);
    for (int i = 0; i < count; i++) {
        const Screen *one = NULL;
        for (int k = 0; k < count; k++) if (EqualRect(&s.all[k].whole, &want[i].whole)) one = &s.all[k];
        ok &= one && fabs(one->x - want[i].x) < 0.01 && fabs(one->y - want[i].y) < 0.01;
        snprintf(got + strlen(got), sizeof got - strlen(got), "%g %g; ", one ? one->x : -1, one ? one->y : -1);
        /* What is in the middle of it is found there again. */
        if (one) ok &= screen_at(&s, one->x + width_of(one) / 2, one->y + height_of(one) / 2) == one;
    }
    printf(ok ? "ok    %s\n" : "FAIL  %s: %s\n", name, got);
    wrong += !ok;
}

int main(void) {
    arranged("one display is at the start", 1, (Want[]){{{0, 0, 1920, 1080}, 1, 0, 0}});
    arranged("one to the right begins where the main one ends", 2, (Want[]){{{0, 0, 3840, 2160}, 2, 0, 0}, {{3840, 0, 5760, 1080}, 1, 1920, 0}});
    arranged("one to the left is as wide as its own points", 2, (Want[]){{{0, 0, 1920, 1080}, 1, 0, 0}, {{-3840, 0, 0, 2160}, 2, -1920, 0}});
    arranged("one above, shifted", 2, (Want[]){{{0, 0, 3000, 2000}, 2, 0, 0}, {{1000, -1200, 2600, 0}, 1, 500, -1200}});
    arranged("a third one beside the second", 3, (Want[]){{{0, 0, 1920, 1080}, 1, 0, 0}, {{1920, 0, 4480, 1440}, 1.25, 1920, 0}, {{4480, 0, 6400, 1080}, 1, 3968, 0}});
    arranged("one that touches none keeps its distance", 2, (Want[]){{{0, 0, 2000, 1000}, 2, 0, 0}, {{3000, 0, 4000, 1000}, 1, 1500, 0}});
    /* The one below is wider in points than the dense one above it, so the one on the right goes on beyond it. */
    arranged("none covers another", 3, (Want[]){{{0, 0, 2000, 1000}, 2, 0, 0}, {{2000, 0, 3000, 1000}, 1, 2000, 0}, {{0, 1000, 2000, 2000}, 1, 0, 500}});
    return wrong != 0;
}
