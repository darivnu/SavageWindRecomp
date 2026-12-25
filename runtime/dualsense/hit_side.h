// Which side of the screen something happens on, for the effects that lean to one side of the controller (a blow, an
// explosion). Sides are the camera's, not Link's: what is seen on the left is felt on the left, wherever he looks.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Where an actor stands, or Link. False: the object is not what it should be, and p is not to be used.
bool hit_actor_position(uint64_t actor, float p[3]);
bool hit_link_position(float p[3]);

// The side of a point as Link's camera sees it, for ds_effect_play: -HIT_SIDE_MAX left .. HIT_SIDE_MAX right, 0 in front,
// behind, on top of him or when the camera is not known.
#define HIT_SIDE_MAX .8f  // (the far side keeps a little: a blow is felt by both hands)
float hit_side_of(const float p[3]);

// Who strikes Link in the blow he is taking right now, read from his damage object (link: his guest address). The actor
// is the attacker or what hit him (an arrow). False: nobody there, or nothing that can be trusted.
bool hit_attacker(uint64_t link, uint64_t *actor);
// ... and the side it comes from; `unknown` when it can't be told. SAVAGEWIND_HAPTICS_EVENTS=1 logs what was found.
float hit_attacker_side(uint64_t link, float unknown);
