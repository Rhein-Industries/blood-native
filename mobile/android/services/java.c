/* Two of Android's own pages that no package has a word for: a calendar over the activity, and a menu beside a view.
 * main.blood calls these after a step, with what `android.java`, `android.view` and `android.listener` give. */
#include <stddef.h>
#include <stdint.h>
#if defined(__ANDROID__) || __has_include(<jni.h>)
#include <jni.h>
#endif

#ifdef JNI_VERSION_1_6

static jobject object(uint64_t p) { return (jobject)(uintptr_t)p; }

/* Whether all went well. What Java complained of does not go on into the host. */
static uint32_t fine(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return 1;
    (*env)->ExceptionDescribe(env);
    (*env)->ExceptionClear(env);
    return 0;
}

/* new DatePickerDialog(activity, listener, year, month, day).show() */
uint32_t services_calendar(void *java, uint64_t activity, uint64_t listener, int32_t year, int32_t month, int32_t day) {
    JNIEnv *env = java;
    if (!env || !activity || !listener) return 0;
    jclass type = (*env)->FindClass(env, "android/app/DatePickerDialog");
    jmethodID make = type ? (*env)->GetMethodID(env, type, "<init>", "(Landroid/content/Context;Landroid/app/DatePickerDialog$OnDateSetListener;III)V") : NULL;
    jobject dialog = make ? (*env)->NewObject(env, type, make, object(activity), object(listener), (jint)year, (jint)month, (jint)day) : NULL;
    if (dialog) (*env)->CallVoidMethod(env, dialog, (*env)->GetMethodID(env, type, "show", "()V"));
    return fine(env);
}

/* menu = new PopupMenu(activity, view); menu.getMenu().add("Copy"); ... menu.show() */
uint32_t services_menu(void *java, uint64_t activity, uint64_t view, uint64_t listener) {
    JNIEnv *env = java;
    if (!env || !activity || !view || !listener) return 0;
    jclass type = (*env)->FindClass(env, "android/widget/PopupMenu");
    jmethodID make = type ? (*env)->GetMethodID(env, type, "<init>", "(Landroid/content/Context;Landroid/view/View;)V") : NULL;
    jobject popup = make ? (*env)->NewObject(env, type, make, object(activity), object(view)) : NULL;
    jobject menu = popup ? (*env)->CallObjectMethod(env, popup, (*env)->GetMethodID(env, type, "getMenu", "()Landroid/view/Menu;")) : NULL;
    if (menu) {
        jmethodID add = (*env)->GetMethodID(env, (*env)->FindClass(env, "android/view/Menu"), "add", "(Ljava/lang/CharSequence;)Landroid/view/MenuItem;");
        const char *items[] = {"Copy", "Move", "Rename"};
        for (int i = 0; i < 3; i++) (*env)->CallObjectMethod(env, menu, add, (*env)->NewStringUTF(env, items[i]));
        (*env)->CallVoidMethod(env, popup, (*env)->GetMethodID(env, type, "setOnMenuItemClickListener", "(Landroid/widget/PopupMenu$OnMenuItemClickListener;)V"), object(listener));
        (*env)->CallVoidMethod(env, popup, (*env)->GetMethodID(env, type, "show", "()V"));
    }
    return fine(env);
}

#else

/* A computer without a JDK. */
uint32_t services_calendar(void *java, uint64_t activity, uint64_t listener, int32_t year, int32_t month, int32_t day) {
    (void)java, (void)activity, (void)listener, (void)year, (void)month, (void)day;
    return 0;
}
uint32_t services_menu(void *java, uint64_t activity, uint64_t view, uint64_t listener) { (void)java, (void)activity, (void)view, (void)listener; return 0; }

#endif
