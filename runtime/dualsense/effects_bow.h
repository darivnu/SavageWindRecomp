// The haptic effects of Link's bow: the wood while he draws it, the string on R2, and the shot. The game code calls these
// two (tools/patches.py _bow_draw, _bow_shoot), which only read. Only Link's bow comes here, never an enemy's.
#pragma once
#include <stdint.h>

void rt_bow_draw(uint32_t drawn_bits);  // every frame of his bow: how far it is drawn, 0..1 (a float's bits); 0: not
void rt_bow_shoot(void);                // he lets an arrow go
