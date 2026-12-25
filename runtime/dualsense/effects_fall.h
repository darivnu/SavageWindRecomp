// The haptic effects of Link's free fall and of teleporting. The game code calls these two every frame of PlayerFall and
// of PlayerWarp (tools/patches.py _fall_tick, _warp_tick), which only read. action: the guest address of the action.
#pragma once
#include <stdint.h>

void rt_fall_tick(uint64_t action);
void rt_warp_tick(uint64_t action);
