// Link's weapon as haptic effects: its swing, its hits and what they land on; its break comes with the wear (ds_wear.h).
// What the game already vibrates for (jump and plunging attacks, the two-handed spin, a parried swing) is left to it.
//
// A hit takes two of the game's events, a few ms apart and in either order: the cost it has for the weapon, which says
// whose weapon it was, and the contact, which says what it landed on. The first gives the blow, both together the
// material's own touch on top.
#pragma once
#include <stdint.h>

#include "ds_wear.h"
#include "link_actions.h"

// Link starts an action (link_actions.c), on the game's thread that runs him. Anything but a swing: nothing.
void ds_weapon_action(LinkAction a);
// A weapon's hit costs it some durability: life is the guest object that takes it, cost the game's, taken what is really
// taken off (0 with Unbreakable weapons), left the durability before. Enemies' weapons come here too. From the game code.
void rt_weapon_cost(uint64_t life, uint32_t cost, uint32_t taken, int32_t left);
// A contact event that is not Link's own body (haptic_contacts.c): type and struck are its ContactType and material_b.
void ds_weapon_contact(unsigned type, unsigned struck);
// What Link has equipped of a kind, read off the pouch: its actor's name ("Weapon_Shield_001"; NULL: none, or no game
// yet) and its value, the durability in hundredths or how many arrows. The name is the game's memory: do not keep it.
typedef enum { DS_ITEM_WEAPON, DS_ITEM_BOW, DS_ITEM_ARROW, DS_ITEM_SHIELD } DsItemType;  // (the game's numbers)
typedef struct { const char *name; int32_t value; } DsItem;
DsItem ds_equipped_item(DsItemType type);
// The weapon Link has equipped: DS_GEAR_SWORD, _LSWORD or _SPEAR; DS_GEAR_OTHER with none. Reads the pouch.
DsGear ds_weapon_equipped(void);
