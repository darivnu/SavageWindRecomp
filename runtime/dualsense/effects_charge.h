// The haptic effects of what Link keeps up: charging his weapon for a spin attack, and holding something with Magnesis.
// The game code calls these two (tools/patches.py _spin_charge, _magnesis_hold), which only read.
#pragma once
#include <stdint.h>

// Every frame he charges on foot. action: the guest address of the attack action (its two charge times, in seconds, are
// behind pointers at +0xb0 and +0xb8); rate, frames: bits of the floats the game is about to work the charge out from.
void rt_spin_charge(uint64_t action, uint32_t rate, uint32_t frames);
void rt_magnesis_hold(void);  // every frame Magnesis holds something
