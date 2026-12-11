// doomgeneric platform layer for Sony a6500 (Android 4.1, API 16).
#include <jni.h>
#include <android/log.h>
#include <android/bitmap.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#include "doomgeneric.h"
#include "doomkeys.h"
#include "camlog.h"

void cam_installCrashHandler(void);
uint64_t cam_prof[PROF_SLOTS];
void I_AtExit(void (*func)(void), int run_if_error);

// ---- release the Sony audio session before Doom exits the process itself ----
// Doom's "Quit Game" (and I_Error) end with exit() on the game thread, so Android's onPause never runs;
// a firmware audio session left open blocks all later sessions until the camera reboots.
static jclass s_audioClass = NULL;
static JNIEnv *s_env;

static void cam_stopAudio(void)
{
    static int done = 0;
    if (done || !s_audioClass || !s_env) return;
    done = 1;
    jmethodID m = (*s_env)->GetStaticMethodID(s_env, s_audioClass, "stopCurrent", "()V");
    if (m) (*s_env)->CallStaticVoidMethod(s_env, s_audioClass, m);
    if ((*s_env)->ExceptionCheck(s_env)) (*s_env)->ExceptionClear(s_env);
    __android_log_print(ANDROID_LOG_INFO, "CamDoom", "audio released before exit");
}

#define TAG "CamDoom"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

extern int key_nextweapon, key_prevweapon;

// ---- frame output: Doom writes into a Java Bitmap (RGB_565, the surface format), Java draws it with Canvas ----
static JNIEnv *s_env = NULL;      // valid only during nativeInit / nativeTick (game thread)
static jobject s_bitmap = NULL;
static int s_frameDrawn = 0;

void DG_DrawFrame(void) {}   // unused: I_FinishUpdate calls DG_DrawFrame8 (CAMDOOM)

void HU_CamDrawMessage(uint16_t *px, int stride, const uint32_t *pal2);   // hu_stuff.c

// ---- on-screen touch buttons (run forward / back); hit testing is in DoomActivity.touch() ----
// Boxes must match DoomActivity.TOUCH_FWD / TOUCH_BACK.
static const int s_touchBox[2][4] = { { 10, 228, 92, 310 }, { 10, 318, 92, 400 } };
static volatile int s_touchHeld;   // bit 0 forward, bit 1 back

JNIEXPORT void JNICALL
Java_dev_camdoom_DoomActivity_nativeSetTouch(JNIEnv *env, jclass cls, jint held)
{
    s_touchHeld = held;
}

static inline uint16_t towardWhite(uint16_t p, int a)   // a: 0..256
{
    int r = p >> 11, g = (p >> 5) & 63, b = p & 31;
    r += ((31 - r) * a) >> 8;
    g += ((63 - g) * a) >> 8;
    b += ((31 - b) * a) >> 8;
    return (uint16_t)(r << 11 | g << 5 | b);
}

// Translucent rounded box with a 2 px edge and a triangle pointing up or down.
static void drawTouchButton(char *px, int stride, const int *box, int up, int pressed)
{
    const int x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3], R = 10;
    const int fill = pressed ? 120 : 50, edge = 110, arrow = 150;
    const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    const int h = (y1 - y0) * 22 / 100, w = (x1 - x0) * 28 / 100;
    const int apex = up ? cy - h : cy + h;
    for (int y = y0; y < y1; y++) {
        uint16_t *o = (uint16_t *)(px + y * stride);
        int dy = y < y0 + R ? y0 + R - y : y >= y1 - R ? y - (y1 - R - 1) : 0;
        int t = up ? y - apex : apex - y;          // distance from the apex towards the base
        int half = (t >= 0 && t <= 2 * h) ? w * t / (2 * h) : -1;
        for (int x = x0; x < x1; x++) {
            int dx = x < x0 + R ? x0 + R - x : x >= x1 - R ? x - (x1 - R - 1) : 0;
            int d2 = dx * dx + dy * dy;
            if (d2 > R * R) continue;
            int a;
            if (half >= 0 && x >= cx - half && x <= cx + half) a = arrow;
            else if (x < x0 + 2 || x >= x1 - 2 || y < y0 + 2 || y >= y1 - 2 || d2 > (R - 2) * (R - 2)) a = edge;
            else a = fill;
            o[x] = towardWhite(o[x], a);
        }
    }
}

// Fast path: 320x200 palette indices -> 640x480 RGB565 bitmap. Horizontally each pixel is doubled
// (pal2[i] holds the RGB565 colour twice, one 32-bit store); vertically every 5 source rows become 12 rows
// (2,3,2,3,2), i.e. 200 -> 480: Doom's pixels were meant to be shown 1.2x taller than wide on 4:3 screens.
void DG_DrawFrame8(const uint8_t *src, const uint32_t *pal2)
{
    static const uint8_t reps[5] = { 2, 3, 2, 3, 2 };
    if (!s_env || !s_bitmap) return;
    AndroidBitmapInfo info;
    void *px;
    if (AndroidBitmap_getInfo(s_env, s_bitmap, &info) != 0) return;
    if (info.format != ANDROID_BITMAP_FORMAT_RGB_565 || info.width < 640 || info.height < 480) return;
    if (AndroidBitmap_lockPixels(s_env, s_bitmap, &px) != 0) return;
    char *row = (char *)px;
    for (int y = 0; y < 200; y++) {
        uint32_t *o = (uint32_t *)row;
        const uint32_t *in = (const uint32_t *)(src + y * 320);
        for (int x = 0; x < 80; x++) {
            uint32_t q = in[x];               // 4 source pixels, little-endian
            o[0] = pal2[q & 0xff];
            o[1] = pal2[(q >> 8) & 0xff];
            o[2] = pal2[(q >> 16) & 0xff];
            o[3] = pal2[q >> 24];
            o += 4;
        }
        int n = reps[y % 5];
        for (int r = 1; r < n; r++) memcpy(row + r * info.stride, row, 1280);
        row += n * info.stride;
    }
    HU_CamDrawMessage((uint16_t *)px, info.stride, pal2);   // pickup messages, drawn 1.5x larger
    int th = s_touchHeld;
    drawTouchButton((char *)px, info.stride, s_touchBox[0], 1, th & 1);
    drawTouchButton((char *)px, info.stride, s_touchBox[1], 0, th & 2);
    AndroidBitmap_unlockPixels(s_env, s_bitmap);
    s_frameDrawn = 1;
}

// ---- input ---------------------------------------------------------------
#define KEYQUEUE_SIZE 64
static pthread_mutex_t s_keyLock = PTHREAD_MUTEX_INITIALIZER;
static unsigned short s_keys[KEYQUEUE_SIZE];
static unsigned s_keyW = 0, s_keyR = 0;

extern int menuactive;   // m_menu.c (boolean is an int-sized enum here)

JNIEXPORT jboolean JNICALL
Java_dev_camdoom_DoomActivity_nativeMenuActive(JNIEnv *env, jclass cls)
{
    return menuactive ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_dev_camdoom_DoomActivity_nativeKey(JNIEnv *env, jclass cls, jint key, jboolean pressed)
{
    pthread_mutex_lock(&s_keyLock);
    if ((s_keyW + 1) % KEYQUEUE_SIZE != s_keyR) {
        s_keys[s_keyW] = (unsigned short)(((pressed ? 1 : 0) << 8) | (key & 0xff));
        s_keyW = (s_keyW + 1) % KEYQUEUE_SIZE;
    }
    pthread_mutex_unlock(&s_keyLock);
}

int DG_GetKey(int *pressed, unsigned char *key)
{
    int got = 0;
    pthread_mutex_lock(&s_keyLock);
    if (s_keyR != s_keyW) {
        unsigned short d = s_keys[s_keyR];
        s_keyR = (s_keyR + 1) % KEYQUEUE_SIZE;
        *pressed = d >> 8;
        *key = d & 0xff;
        got = 1;
    }
    pthread_mutex_unlock(&s_keyLock);
    return got;
}

// ---- misc platform functions --------------------------------------------
void DG_Init(void)
{
    cam_trace("DG_Init");
    key_nextweapon = ']';
    key_prevweapon = '[';
}

void DG_SleepMs(uint32_t ms) { usleep(ms * 1000); }

uint32_t DG_GetTicksMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000);
}

void DG_SetWindowTitle(const char *title) { LOGI("title: %s", title); }

// ---- entry points (called from the Java "doom" thread) ----------------
JNIEXPORT void JNICALL
Java_dev_camdoom_DoomActivity_nativeInit(JNIEnv *env, jclass cls, jstring jdir, jobjectArray jargs, jobject bitmap)
{
    cam_installCrashHandler();
    cam_trace("nativeInit start");
    jclass ac = (*env)->FindClass(env, "dev/camdoom/SonyAudio");
    if (ac) s_audioClass = (*env)->NewGlobalRef(env, ac);
    atexit(cam_stopAudio);   // fallback for any other exit() path

    const char *dir = (*env)->GetStringUTFChars(env, jdir, NULL);
    mkdir(dir, 0777);
    if (chdir(dir) != 0) LOGI("chdir(%s) failed", dir);   // config + saves go to the cwd
    (*env)->ReleaseStringUTFChars(env, jdir, dir);

    int argc = (*env)->GetArrayLength(env, jargs);
    char **argv = calloc(argc + 1, sizeof(char *));
    for (int i = 0; i < argc; i++) {
        jstring s = (jstring)(*env)->GetObjectArrayElement(env, jargs, i);
        const char *c = (*env)->GetStringUTFChars(env, s, NULL);
        argv[i] = strdup(c);
        (*env)->ReleaseStringUTFChars(env, s, c);
        LOGI("argv[%d] = %s", i, argv[i]);
    }

    s_env = env; s_bitmap = bitmap;
    cam_trace("doomgeneric_Create ...");
    doomgeneric_Create(argc, argv);
    cam_trace("doomgeneric_Create done");
    I_AtExit(cam_stopAudio, 1);   // registered last, so it runs first: before sound/music shutdown
    s_env = NULL; s_bitmap = NULL;
}

JNIEXPORT jboolean JNICALL
Java_dev_camdoom_DoomActivity_nativeTick(JNIEnv *env, jclass cls, jobject bitmap)
{
    static int ticks = 0;
    s_env = env; s_bitmap = bitmap; s_frameDrawn = 0;
    if (ticks < 5) cam_trace("tick %d", ticks);
    doomgeneric_Tick();
    if (ticks < 5) cam_trace("tick %d done, drawn=%d", ticks, s_frameDrawn);
    ticks++;
    if (ticks % 200 == 0) {
        static const char *names[PROF_SLOTS] = { "tics", "display", "render", "convert", "drawframe" };
        char line[256]; int n = 0;
        for (int i = 0; i < PROF_SLOTS; i++) {
            n += snprintf(line + n, sizeof line - n, " %s=%.2f", names[i], cam_prof[i] / 200 / 1e6);
            cam_prof[i] = 0;
        }
        __android_log_print(ANDROID_LOG_INFO, "CamDoom-prof", "ms/tick:%s", line);
    }
    s_env = NULL; s_bitmap = NULL;
    return s_frameDrawn ? JNI_TRUE : JNI_FALSE;
}
