/* The two halves of an app on a phone: the library that Blood makes of it, and the host around that
 * library, which owns the loop. Everything happens on the main thread.
 *
 * The host may call the library only while the library is not calling the host: what happens inside of
 * bn_apply waits until bn_app_step has returned. */
#ifndef BLOOD_NATIVE_MOBILE_HOST_H
#define BLOOD_NATIVE_MOBILE_HOST_H

#include <stddef.h>
#include <stdint.h>

/* ---- what the library brings ---- */

/* Makes the app, with what bn_keep was given at its last life or nothing. The result is for the
 * functions below; 0 means that the app failed. */
uint64_t bn_app_start(const uint8_t *saved, size_t len);
/* Gives the app one event (see desktop/host/bn_wire.h) at the time `now`, in milliseconds, or no
 * bytes when only time has passed or bn_wake was called. Returns in how many milliseconds to call again
 * at the latest, or a number below 0 if nothing is due. The app draws nothing before BN_EV_ENV has told it a size, and
 * wants to know the language (BN_EV_LOCALE) before that. BN_OVER: see BN_EV_FAILED. */
double bn_app_step(uint64_t app, const uint8_t *event, size_t len, double now);
/* Has the app hand its state to bn_keep, to be able to go on after the system has ended it. */
void bn_app_save(uint64_t app);
/* Ends the app. */
void bn_app_stop(uint64_t app);

/* A function of the library returns 0 if the app failed inside of it. These say so, right after the
 * call. A code of 0 means that all is well. */
int32_t blood_last_trap_code(void);
const char *blood_last_trap_msg(void);

/* The app can go on as it was before the event that it failed at. For that the host removes every view, and
 * calls bn_app_step with an event of this kind that has the reason as its text; the app then draws itself
 * anew. What it had asked the system for before that event, such as a dark look, still holds, and it does not
 * ask again; what it asked for during that event does not. BN_OVER comes back from an app that does not want
 * to go on or fails too often: the host should end it. */
enum { BN_EV_FAILED = 201 };
#define BN_OVER (-2.0)

/* An event with this node, for BN_EV_ENV and BN_EV_LOCALE: an empty view has taken the place of the
 * one before, so the app has to build everything again. */
#define BN_NEW_VIEWS 1

/* ---- what the host brings; see desktop/host/native_host.h for the first two ----
 *
 * It also compiles desktop/host/post.c, which has bn_post: code outside the view tells the app
 * something with that, from any thread. */

uint32_t bn_apply(const uint8_t *bytes, size_t len);
void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap);
/* Asks for one BN_EV_FRAME when the next frame is due. */
void bn_want_frame(void);
/* The app has nothing more to do. The host ends it if the system allows that. */
void bn_quit(void);
/* Has bn_app_step called soon with no bytes. It comes from any thread, and also from inside of
 * bn_app_step. */
void bn_wake(void);
/* The state to keep, from inside of bn_app_save. */
void bn_keep(const uint8_t *state, size_t len);

#endif
