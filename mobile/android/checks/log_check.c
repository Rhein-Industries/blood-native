// Checks what host/log.c makes of what is printed, on any system with pipes: see run.sh.
#define _GNU_SOURCE
#include "../host/log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char got[20000];

static void note(int priority, const char *tag, const char *line) {
    if (strcmp(tag, "blood")) abort();
    snprintf(got + strlen(got), sizeof got - strlen(got), "%c%s|", priority == BN_LOG_WARN ? 'W' : 'I', line);
}

static void expect(const char *want) {
    if (strcmp(got, want)) {
        fprintf(stderr, "got  %s\nwant %s\n", got, want);
        exit(1);
    }
    got[0] = 0;
}

int main(void) {
    static BnLines l = {.priority = BN_LOG_INFO};
    bn_log_add(&l, "one\ntw", 6, note);
    expect("Ione|");
    bn_log_add(&l, "o\r\n\nthr\0ee\n", 11, note);
    expect("Itwo|Ithr ee|");
    bn_log_add(&l, "rest", 4, note);
    bn_log_add(&l, "", 0, note);
    bn_log_add(&l, "", 0, note);
    expect("Irest|");
    // Two bytes for each letter, so that the longest line would end inside of one.
    for (int shift = 0; shift < 2; shift++) {
        if (shift) bn_log_add(&l, "x", 1, note);
        for (int i = 0; i < 3000; i++) bn_log_add(&l, "\xc3\xa9", 2, note);
        bn_log_add(&l, "\n", 1, note);
        char *cut = strchr(got, '|');
        size_t first = (size_t)(cut - got) - 1;
        if (first < 3990 || first > 3999 || (cut[-1] & 0xc0) != 0x80 || (unsigned char)cut[2] != 0xc3) { fprintf(stderr, "cut inside of a letter, after %zu bytes\n", first); return 1; }
        if (strlen(got) != 6000 + (size_t)shift + 4) { fprintf(stderr, "%zu bytes\n", strlen(got)); return 1; }
        got[0] = 0;
    }
    int out[2], err[2];
    if (pipe(out) || pipe(err)) return 1;
    dprintf(out[1], "a\nb");
    dprintf(err[1], "trap\n");
    close(out[1]);
    close(err[1]);
    bn_log_pump(out[0], err[0], note);
    // The two pipes have no order between them.
    if (!strstr(got, "Ia|") || !strstr(got, "Ib|") || !strstr(got, "Wtrap|") || strlen(got) != 12) { fprintf(stderr, "got %s\n", got); return 1; }
    puts("log: ok");
    return 0;
}
