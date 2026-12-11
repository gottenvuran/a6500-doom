#include <jni.h>
#include <stdio.h>

JNIEXPORT jstring JNICALL
Java_dev_camdoom_hello_MainActivity_nativeHello(JNIEnv *env, jclass cls)
{
    char buf[128];
#if defined(__ARM_ARCH_7A__)
    const char *arch = "armv7-a";
#else
    const char *arch = "unknown";
#endif
    snprintf(buf, sizeof buf, "C kodu calisiyor (%s, sizeof(void*)=%d)", arch, (int)sizeof(void *));
    return (*env)->NewStringUTF(env, buf);
}
