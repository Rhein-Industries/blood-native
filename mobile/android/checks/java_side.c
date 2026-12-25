/* What an app does with Android's own functions, in C: `asks.blood` calls it after a step. */
#include "../host/bn_android.h"
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static size_t put(uint8_t *out, size_t cap, const char *text) {
    size_t n = strlen(text);
    if (n > cap) n = cap;
    memcpy(out, text, n);
    return n;
}

static JNIEnv *env_of(void) { return bn_java_env(); }

/* `activity.getLocalClassName()`, and whether the rest is there. */
size_t checks_names(uint8_t *out, size_t cap) {
    JNIEnv *env = env_of();
    jobject activity = bn_java_activity();
    if (!env || !activity) return put(out, cap, "nothing of Java is here");
    jmethodID m = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, activity), "getLocalClassName", "()Ljava/lang/String;");
    jstring name = (*env)->CallObjectMethod(env, activity, m);
    const char *utf = (*env)->GetStringUTFChars(env, name, NULL);
    char all[256];
    snprintf(all, sizeof all, "%s vm=%d context=%d page=%d none=%d", utf, bn_java_vm() != NULL, bn_java_context() != NULL, bn_java_view(1) != NULL, bn_java_view(12345) == NULL);
    (*env)->ReleaseStringUTFChars(env, name, utf);
    return put(out, cap, all);
}

/* Calls a listener, as Java would. */
size_t checks_listener(uint8_t *out, size_t cap, uint64_t object) {
    JNIEnv *env = env_of();
    jobject it = (jobject)(uintptr_t)object;
    if (!it) {
        (*env)->ExceptionClear(env);
        return put(out, cap, "no listener");
    }
    (*env)->CallVoidMethod(env, it, (*env)->GetMethodID(env, (*env)->FindClass(env, "java/lang/Runnable"), "run", "()V"));
    jmethodID m = (*env)->GetMethodID(env, (*env)->FindClass(env, "java/util/Comparator"), "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
    char all[64];
    snprintf(all, sizeof all, "compared %d", (*env)->CallIntMethod(env, it, m, (*env)->NewStringUTF(env, "a"), NULL));
    return put(out, cap, all);
}

static void *elsewhere(void *data) {
    (void)data;
    bn_android_post((const uint8_t *)"do", 2, (const uint8_t *)"noted", 5);
    return NULL;
}

/* A thread that Java knows nothing of. */
size_t checks_thread(uint8_t *out, size_t cap) {
    pthread_t t;
    if (pthread_create(&t, NULL, elsewhere, NULL)) return put(out, cap, "no thread");
    pthread_join(t, NULL);
    return put(out, cap, "told");
}
