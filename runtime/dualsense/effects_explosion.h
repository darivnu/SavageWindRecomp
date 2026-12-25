// The haptic effect of an explosion: stronger the nearer it is to Link. The game code calls it for remote bombs, barrels
// and bomb arrows, whoever set them off (tools/patches.py _explosion), and it only reads.
#pragma once
#include <stdint.h>

void rt_explosion(uint64_t action);  // the action that blows it up (guest address); its actor is at +8
