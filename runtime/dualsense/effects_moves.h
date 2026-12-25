// The haptic effects of Link's perfect guard and moves (rolls, hops, slides, the flurry rush, getting on and off a
// horse or the Master Cycle Zero) and of Stasis. Everything here runs on the game's threads and only reads.
#pragma once
#include "haptic_contacts.h"
#include "link_actions.h"

void effects_moves_action(LinkAction a);               // Link starts an action (link_actions.c)
void effects_moves_contact(const HapticContact *k);    // a contact event, anyone's (haptic_contacts.c)
// A blow is parried: a perfect guard, or Daruk's Protection taking it (tools/patches.py _parry_hit). link: Link's actor.
void rt_parry_hit(uint64_t link);
// Link's hold slips as he climbs, in the rain above all: once per slip (tools/patches.py _climb_slip).
void rt_climb_slip(void);
// Every frame Link rides a horse (improved_horse.c rt_horse_ride) or the Master Cycle Zero (effects_movement.c).
void effects_moves_ride(void);
