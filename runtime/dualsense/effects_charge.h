// The haptic effects of what Link keeps up: charging his weapon for a spin attack, and holding something with Magnesis.
// The game code calls these (tools/patches.py _spin_charge, _spin_heavy, _magnesis_hold), which only read.
#pragma once
#include <stdint.h>

// Every frame he charges a one-handed weapon or a spear on foot. action: the guest address of the attack action (its
// two charge times, in seconds, are behind pointers at +0xb0 and +0xb8); rate, frames: bits of the floats the game is
// about to work the charge out from.
void rt_spin_charge(uint64_t action, uint32_t rate, uint32_t frames);
// Every frame of PlayerCutTurnLSword (action): a two-handed weapon does not charge, it spins faster and faster while
// the button is held.
void rt_spin_heavy(uint64_t action);
void rt_magnesis_hold(void);  // every frame Magnesis holds something
