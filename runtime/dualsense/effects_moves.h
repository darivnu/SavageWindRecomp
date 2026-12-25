// The haptic effects of Link's perfect guard and moves (rolls, hops, slides, the flurry rush, getting on and off a horse), of Stasis and
// of trees coming down. Everything here runs on the game's threads and only reads.
#pragma once
#include "haptic_contacts.h"
#include "link_actions.h"

void effects_moves_action(LinkAction a);               // Link starts an action (link_actions.c)
void effects_moves_contact(const HapticContact *k);    // a contact event, anyone's (haptic_contacts.c)
// A blow is parried: a perfect guard, or Daruk's Protection taking it (tools/patches.py _parry_hit). link: Link's actor.
void rt_parry_hit(uint64_t link);
void effects_moves_ride(void);                         // every frame Link rides a horse (improved_horse.c rt_horse_ride)
