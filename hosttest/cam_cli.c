// Headless doomgeneric for running directly from `adb shell` on the camera (no Java/JNI).
// Usage: camdoom-cli -iwad <wad> [-ticks N]
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <string.h>
#include "doomgeneric.h"

extern int key_nextweapon, key_prevweapon;
static int frames = 0;

void DG_Init(void) { printf("[cli] DG_Init\n"); key_nextweapon = ']'; key_prevweapon = '['; }
void DG_DrawFrame(void) { frames++; }
void DG_SleepMs(uint32_t ms) { usleep(ms * 1000); }
uint32_t DG_GetTicksMs(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000);
}
void DG_SetWindowTitle(const char *t) { printf("[cli] title: %s\n", t); }
int DG_GetKey(int *pressed, unsigned char *key) { return 0; }

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    int ticks = 350;
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "-ticks")) ticks = atoi(argv[i + 1]);
    printf("[cli] start\n");
    doomgeneric_Create(argc, argv);
    printf("[cli] create done\n");
    for (int i = 0; i < ticks; i++) {
        doomgeneric_Tick();
        if (i % 35 == 0) printf("[cli] tick %d frames %d\n", i, frames);
    }
    printf("[cli] OK\n");
    return 0;
}
