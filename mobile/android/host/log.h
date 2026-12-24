// What the app prints, for the log of the device. See log.c.
#ifndef BLOOD_ANDROID_LOG_H
#define BLOOD_ANDROID_LOG_H

#include <stddef.h>

// Priorities as Android numbers them.
enum { BN_LOG_INFO = 4, BN_LOG_WARN = 5 };

// Lines being put together from what is read in parts.
typedef struct {
    int priority;
    size_t used;
    // As long as a line of the log may be.
    char line[4000];
} BnLines;

typedef void (*BnLogWrite)(int priority, const char *tag, const char *line);

// Hands over every line that is complete, without its end. One that is too long goes in parts, which
// end between two letters. With no bytes it hands over what is left.
void bn_log_add(BnLines *l, const char *bytes, size_t n, BnLogWrite write);

// Reads both pipes until all who could write into them have closed them, and hands over their lines.
void bn_log_pump(int out, int err, BnLogWrite write);

// Has all that this process prints from now on go into the log of the device, which nobody would see
// otherwise. Does nothing on other systems.
void bn_log_open(void);

#endif
