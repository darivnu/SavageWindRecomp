// The haptic wind of Link's free fall. The game code calls this every frame of PlayerFall (tools/patches.py _fall_tick),
// which only reads. action: the guest address of the action.
#pragma once
#include <stdint.h>

void rt_fall_tick(uint64_t action);
