// Link's weapon as haptic effects: its swing here; its hits come with the game's contact events, its break with the wear
// (ds_wear.h). What the game already vibrates for (jump and plunging attacks, the two-handed spin, a parried swing) is
// left to it.
#pragma once
#include <stdint.h>

#include "ds_wear.h"
#include "link_actions.h"

// Link starts an action (link_actions.c), on the game's thread that runs him. Anything but a swing: nothing.
void ds_weapon_action(LinkAction a);
// The weapon Link has equipped: DS_GEAR_SWORD, _LSWORD or _SPEAR; DS_GEAR_OTHER with none. Reads the pouch.
DsGear ds_weapon_equipped(void);
