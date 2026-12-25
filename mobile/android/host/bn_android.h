/* What the host hands to code of the app in C that calls Java itself. The package `android` has the same for Blood, to
 * pass on to such code.
 *
 * Those from bn_java_env on work while Java waits for one of the exports of the app, on the main thread, and give NULL
 * at any other time. What they give is a local reference: it lasts until the export returns. Make a global one of what
 * you keep. */
#ifndef BN_ANDROID_H
#define BN_ANDROID_H
#include <stddef.h>
#include <stdint.h>

/* The JavaVM *, from any thread, or NULL before the library was loaded. */
void *bn_java_vm(void);
/* The JNIEnv * of this thread. */
void *bn_java_env(void);
/* The android.content.Context of the application. */
void *bn_java_context(void);
/* The activity that shows the app, or NULL. */
void *bn_java_activity(void);
/* The android.view.View of a node, for what points at it, or NULL. Change nothing about it. */
void *bn_java_view(uint64_t id);
/* An object that has these interfaces of Java, whose calls the app hears as android.Event.Called with the tag.
 * `types` is their names, each with \n behind it, such as "android.speech.RecognitionListener\n". A name that is
 * none leaves an exception. */
void *bn_java_listener(const uint8_t *tag, size_t tag_len, const uint8_t *types, size_t len);

/* Tells the app something, from any thread: whoever asks for v.post(of) hears it. `of` is ASCII. */
void bn_android_post(const uint8_t *of, size_t of_len, const uint8_t *bytes, size_t len);
#endif
