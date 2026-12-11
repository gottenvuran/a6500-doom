// CamDoom: doomgeneric's i_swap.h maps big-endian reads (used by midifile.c) to SDL helpers.
#include <stdint.h>
uint16_t SDL_SwapBE16(uint16_t x) { return __builtin_bswap16(x); }
uint32_t SDL_SwapBE32(uint32_t x) { return __builtin_bswap32(x); }
