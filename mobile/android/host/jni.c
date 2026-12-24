// Between Java and Blood. `blood.host.NativeProgram` calls the functions below; they call the app's
// exports (`bn_app_*`), which call back through `bn_apply` and the like into `blood.host.Screen`.
// All of it happens on the thread Java called from, before the first call returns.
#define _GNU_SOURCE /* for setenv */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "log.h"
#if defined(__ANDROID__) || __has_include(<jni.h>)
#include <jni.h>
#elif __has_include(<default-java/include/jni.h>)
#include <default-java/include/jni.h>
#elif __has_include(<java-21-openjdk-amd64/include/jni.h>)
#include <java-21-openjdk-amd64/include/jni.h>
#elif __has_include(<java-21-openjdk-arm64/include/jni.h>)
#include <java-21-openjdk-arm64/include/jni.h>
#elif __has_include(<java-17-openjdk-amd64/include/jni.h>)
#include <java-17-openjdk-amd64/include/jni.h>
#elif __has_include(<java-17-openjdk-arm64/include/jni.h>)
#include <java-17-openjdk-arm64/include/jni.h>
#endif

#ifndef JNI_VERSION_1_6

// A computer without a JDK has no Java to call, and only runs the tests that need none.
uint32_t bn_apply(const uint8_t *bytes, size_t len) { (void)bytes; (void)len; return 0; }
void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    (void)kind; (void)bytes; (void)len; (void)w; (void)h; (void)room_w; (void)out; (void)cap;
}
void bn_want_frame(void) {}
void bn_used(void) {}
void bn_post_out(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len) { (void)of; (void)of_len; (void)bytes; (void)len; }
void bn_behind_bars(uint32_t on) { (void)on; }
void bn_quit(void) {}
void bn_keep(const uint8_t *bytes, size_t len) { (void)bytes; (void)len; }
int32_t bn_jni_load(void *vm) { (void)vm; return -1; }

#else

#define WEAK __attribute__((weak))

// What the app exports. Weak, as this file is also linked where there is no app, as in tests.
WEAK uint64_t bn_app_start(const uint8_t *saved, size_t len);
WEAK double bn_app_step(uint64_t app, const uint8_t *event, size_t len, double now);
WEAK void bn_app_save(uint64_t app);
WEAK void bn_app_stop(uint64_t app);

// What the Blood runtime of a library offers: the last trap of an export on this thread.
WEAK int32_t blood_last_trap_code(void);
WEAK const char *blood_last_trap_msg(void);

static struct { jmethodID apply, measure, want_frame, used, post, behind_bars, quit; } methods;

// Whom to call back while Java waits. `kept` is what `bn_keep` handed over.
typedef struct { JNIEnv *env; jobject screen; jbyteArray kept; } Now;
static _Thread_local Now now;

// A failed call into Java leaves an exception that forbids most further calls, and that Java throws
// once we have returned.
static int reachable(void) { return now.env && now.screen && !(*now.env)->ExceptionCheck(now.env); }

static jbyteArray to_java(JNIEnv *env, const uint8_t *bytes, size_t len) {
    jbyteArray out = (*env)->NewByteArray(env, (jsize)len);
    if (out) (*env)->SetByteArrayRegion(env, out, 0, (jsize)len, (const jbyte *)bytes);
    return out;
}

uint32_t bn_apply(const uint8_t *bytes, size_t len) {
    if (!reachable()) return 0;
    JNIEnv *env = now.env;
    jbyteArray buffer = to_java(env, bytes, len);
    if (!buffer) return 0;
    jboolean all = (*env)->CallBooleanMethod(env, now.screen, methods.apply, buffer);
    (*env)->DeleteLocalRef(env, buffer);
    return reachable() && all;
}

void bn_measure(uint32_t kind, const uint8_t *bytes, size_t len, double w, double h, double room_w, double *out, size_t cap) {
    if (!reachable()) return;
    JNIEnv *env = now.env;
    jbyteArray content = to_java(env, bytes, len);
    if (!content) return;
    jdoubleArray size = (*env)->CallObjectMethod(env, now.screen, methods.measure, (jint)kind, content, w, h, room_w);
    if (reachable() && size) (*env)->GetDoubleArrayRegion(env, size, 0, cap < 3 ? (jsize)cap : 3, out);
    if (size) (*env)->DeleteLocalRef(env, size);
    (*env)->DeleteLocalRef(env, content);
}

void bn_want_frame(void) { if (reachable()) (*now.env)->CallVoidMethod(now.env, now.screen, methods.want_frame); }
void bn_used(void) { if (reachable()) (*now.env)->CallVoidMethod(now.env, now.screen, methods.used); }
void bn_behind_bars(uint32_t on) { if (reachable()) (*now.env)->CallVoidMethod(now.env, now.screen, methods.behind_bars, (jboolean)(on != 0)); }

// The name is ASCII: what Java takes as UTF-8 is not quite that.
void bn_post_out(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len) {
    if (!reachable()) return;
    JNIEnv *env = now.env;
    char *name = malloc(of_len + 1);
    if (!name) return;
    for (size_t i = 0; i < of_len; i++) name[i] = of[i] && of[i] < 128 ? (char)of[i] : '?';
    name[of_len] = 0;
    jstring to = (*env)->NewStringUTF(env, name);
    free(name);
    jbyteArray all = to ? to_java(env, bytes, len) : NULL;
    if (all) (*env)->CallVoidMethod(env, now.screen, methods.post, to, all);
    if (all) (*env)->DeleteLocalRef(env, all);
    if (to) (*env)->DeleteLocalRef(env, to);
}

void bn_quit(void) { if (reachable()) (*now.env)->CallVoidMethod(now.env, now.screen, methods.quit); }
void bn_keep(const uint8_t *bytes, size_t len) { if (now.env && !(*now.env)->ExceptionCheck(now.env)) now.kept = to_java(now.env, bytes, len); }

static void fail(JNIEnv *env, const char *text) {
    jclass type = (*env)->FindClass(env, "blood/host/Trap");
    if (type) (*env)->ThrowNew(env, type, text);
}

// An export returns zero after a trap, so ask each time.
static int trapped(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env)) return 1;
    if (!blood_last_trap_code || blood_last_trap_code() == 0) return 0;
    const char *text = blood_last_trap_msg ? blood_last_trap_msg() : NULL;
    fail(env, text && *text ? text : "the app stopped with a trap");
    return 1;
}

static void set_environment(JNIEnv *env, jclass type, jobjectArray all) {
    (void)type;
    jsize n = (*env)->GetArrayLength(env, all);
    for (jsize i = 0; i + 1 < n; i += 2) {
        jstring name = (*env)->GetObjectArrayElement(env, all, i), value = (*env)->GetObjectArrayElement(env, all, i + 1);
        const char *a = name ? (*env)->GetStringUTFChars(env, name, NULL) : NULL, *b = value ? (*env)->GetStringUTFChars(env, value, NULL) : NULL;
        if (a && b) setenv(a, b, 1);
        if (a) (*env)->ReleaseStringUTFChars(env, name, a);
        if (b) (*env)->ReleaseStringUTFChars(env, value, b);
        (*env)->DeleteLocalRef(env, name);
        (*env)->DeleteLocalRef(env, value);
    }
}

static jlong start(JNIEnv *env, jclass type, jbyteArray saved) {
    (void)type;
    if (!bn_app_start || !bn_app_step || !bn_app_stop) { fail(env, "the library does not export bn_app_start, bn_app_step and bn_app_stop"); return 0; }
    jsize len = (*env)->GetArrayLength(env, saved);
    jbyte *bytes = (*env)->GetByteArrayElements(env, saved, NULL);
    if (!bytes) return 0;
    uint64_t app = bn_app_start((const uint8_t *)bytes, (size_t)len);
    int bad = trapped(env);
    (*env)->ReleaseByteArrayElements(env, saved, bytes, JNI_ABORT);
    return bad ? 0 : (jlong)app;
}

static jdouble step(JNIEnv *env, jclass type, jlong app, jobject screen, jbyteArray event, jdouble at) {
    (void)type;
    jsize len = (*env)->GetArrayLength(env, event);
    jbyte *bytes = (*env)->GetByteArrayElements(env, event, NULL);
    if (!bytes) return 0;
    // What the screen does may lead to a step of another app.
    Now before = now;
    now = (Now){.env = env, .screen = screen};
    double wait = bn_app_step((uint64_t)app, (const uint8_t *)bytes, (size_t)len, at);
    now = before;
    int bad = trapped(env);
    (*env)->ReleaseByteArrayElements(env, event, bytes, JNI_ABORT);
    return bad ? 0 : wait;
}

static jbyteArray save(JNIEnv *env, jclass type, jlong app) {
    (void)type;
    if (!bn_app_save) return NULL;
    Now before = now;
    now = (Now){.env = env};
    bn_app_save((uint64_t)app);
    jbyteArray out = now.kept;
    now = before;
    return trapped(env) ? NULL : out;
}

static void stop(JNIEnv *env, jclass type, jlong app) {
    (void)type;
    bn_app_stop((uint64_t)app);
    trapped(env);
}

// Joins `blood.host.NativeProgram` to the functions above. The `JNI_OnLoad` of the app calls it, as
// only what the app itself exports is seen from outside of its library.
jint bn_jni_load(JavaVM *vm) {
    JNIEnv *env;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    jclass screen = (*env)->FindClass(env, "blood/host/Screen");
    if (!screen) return JNI_ERR;
    methods.apply = (*env)->GetMethodID(env, screen, "apply", "([B)Z");
    methods.measure = (*env)->GetMethodID(env, screen, "measure", "(I[BDDD)[D");
    methods.want_frame = (*env)->GetMethodID(env, screen, "wantFrame", "()V");
    methods.used = (*env)->GetMethodID(env, screen, "used", "()V");
    methods.post = (*env)->GetMethodID(env, screen, "post", "(Ljava/lang/String;[B)V");
    methods.behind_bars = (*env)->GetMethodID(env, screen, "behindBars", "(Z)V");
    methods.quit = (*env)->GetMethodID(env, screen, "quit", "()V");
    if ((*env)->ExceptionCheck(env)) return JNI_ERR;
    static const JNINativeMethod natives[] = {
        {"setEnvironment", "([Ljava/lang/String;)V", (void *)set_environment},
        {"start", "([B)J", (void *)start},
        {"step", "(JLblood/host/Screen;[BD)D", (void *)step},
        {"save", "(J)[B", (void *)save},
        {"stop", "(J)V", (void *)stop},
    };
    jclass program = (*env)->FindClass(env, "blood/host/NativeProgram");
    if (!program || (*env)->RegisterNatives(env, program, natives, sizeof natives / sizeof *natives) != JNI_OK) return JNI_ERR;
    bn_log_open();
    return JNI_VERSION_1_6;
}

#endif
