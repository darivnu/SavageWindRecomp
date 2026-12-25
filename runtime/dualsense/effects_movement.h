// The haptic effects of Link's movement: his steps by the ground's material, landings, climbing, swimming, the
// paraglider, shield surfing, and the horse or the Master Cycle Zero he rides. Everything here runs on the game's
// threads and only reads the game's memory.
#pragma once
#include "haptic_contacts.h"
#include "link_actions.h"

void effects_movement_contact(const HapticContact *k);  // a contact of Link's (haptic_contacts.c)
void effects_movement_other(const HapticContact *k);    // someone else's: only what Link rides plays
// The ridden horse's update, every frame Link rides (improved_horse.c rt_horse_ride); action: the riding action, whose
// actor, at +8, is the horse.
void effects_movement_ride(uint64_t action);
// PlayerParashawlGlide's update, every frame Link glides (tools/patches.py _glide_tick); action: its actor, Link, at
// +8.
void rt_glide_tick(uint64_t action);
// The updates of PlayerSwimMove, PlayerShieldRideMove and MotorcycleRiddenByPlayer, every frame Link swims, surfs on his
// shield or rides the Master Cycle Zero (tools/patches.py _movement_tick). The last one's actor, at +8, is the cycle.
void rt_swim_tick(uint64_t action);
void rt_surf_tick(uint64_t action);
void rt_cycle_tick(uint64_t action);
void effects_movement_action(LinkAction a);  // one of Link's actions starts (link_actions.c)
