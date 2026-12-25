// What Link starts doing, by the name the game gives the action (PlayerJump, PlayerLargeDamage...): the common entry for
// the haptic effects that follow one. The game code calls rt_link_action (tools/patches.py _link_action_enter), which
// only reads. When the generator does not recognize the game's code the hook is not there and no action is reported.
// Two kinds of actions are not reported: those whose start does not go through the game's common function (PlayerClimb,
// PlayerParashawlGlide, PlayerSwim, PlayerRideHorse, PlayerBowFall...) and every other actor's.
#pragma once
#include <stdint.h>

typedef enum {
#define X(name, crc) LINK_ACTION_##name,
#include "link_actions_table.h"
#undef X
    LINK_ACTION_COUNT
} LinkAction;

const char *link_action_name(LinkAction a);  // "PlayerJump"; "?" for anything else

// From the game code, on the guest thread that runs Link: crc is the CRC32 of the class name, action the guest address of
// the action object (its actor, Link, at +8), which has not started yet.
void rt_link_action(uint32_t crc, uint64_t action);
