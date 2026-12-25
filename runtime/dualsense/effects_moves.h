// The haptic effects of Link's moves (rolls, hops, slides, the flurry rush, getting off a horse) and of Stasis.
// Everything here runs on the game's threads and only reads.
#pragma once
#include "haptic_contacts.h"
#include "link_actions.h"

void effects_moves_action(LinkAction a);               // Link starts an action (link_actions.c)
void effects_moves_contact(const HapticContact *k);    // a contact event, anyone's (haptic_contacts.c)
