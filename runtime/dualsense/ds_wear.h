// The wear of what Link has equipped, from the game's own store of it (tools/patches.py _no_wear), for the haptic
// effects: only his gear passes there, never an enemy's. Read only.
#pragma once
#include <stdint.h>

typedef enum { DS_GEAR_SWORD, DS_GEAR_LSWORD, DS_GEAR_SPEAR, DS_GEAR_BOW, DS_GEAR_SHIELD, DS_GEAR_OTHER } DsGear;

// type: the game's (0 weapon, 1 bow, 2 arrows, 3 shield); name: the actor's ("Weapon_Lsword_001"), or NULL.
DsGear ds_gear_of(uint32_t type, const char *name);
// The equipped item's value went from oldv to newv, in hundredths; 0: it broke. On the game's threads.
void ds_gear_worn(DsGear gear, int32_t oldv, int32_t newv);
// The game code's call: item is the pouch's entry.
void rt_equipped_wear(uint32_t type, int32_t newv, int32_t oldv, uint64_t item);
