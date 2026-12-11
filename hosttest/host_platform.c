// Host-side harness: runs the same doomgeneric engine headless for N ticks.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include "doomgeneric.h"

extern int key_nextweapon, key_prevweapon;
static int frames = 0;
static uint32_t fake_ms = 0;

void DG_Init(void) { key_nextweapon = ']'; key_prevweapon = '['; }
void DG_DrawFrame(void) { frames++; }
void DG_SleepMs(uint32_t ms) { fake_ms += ms; }
uint32_t DG_GetTicksMs(void) { fake_ms += 5; return fake_ms; }   // fast-forward time
void DG_SetWindowTitle(const char *t) { printf("title: %s\n", t); }
int DG_GetKey(int *pressed, unsigned char *key) {
    static int n = 0; n++;
    // press Enter / Use a few times to get into a game
    if (n % 400 == 100 || n % 400 == 101) { *pressed = (n % 400 == 100); *key = 13; return 1; }
    return 0;
}

int main(int argc, char **argv) {
    doomgeneric_Create(argc, argv);
    for (int i = 0; i < 3000; i++) doomgeneric_Tick();
    printf("OK: %d frames drawn\n", frames);
    return 0;
}
