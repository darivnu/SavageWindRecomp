// The haptic effects of a Guardian's beam while it aims at Link (effects_guardian.c).
#pragma once
#include <stdint.h>

// Every frame a Guardian aims (tools/patches.py _beam_sight). sight: its aiming object; target: the point it aims at,
// three floats (guest addresses).
void rt_beam_sight(uint64_t sight, uint64_t target);
// The sight flashes and goes: it fires (tools/patches.py _beam_fire).
void rt_beam_fire(uint64_t sight);
