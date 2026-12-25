// What L2 and R2 do in the game's own moments (docs/dualsense/gatillos.md): the shield on L2, the bow on R2, and both
// while Link is shocked or frozen. They only read the game's memory. On the game's threads.
#pragma once
#include <stdint.h>

#include "link_actions.h"

void effects_triggers_frame(void);  // once per game frame (runtime/hle/framepace.c rt_vfr_update)
void effects_triggers_action(LinkAction a, uint64_t action);  // Link starts an action (link_actions.c)
void effects_triggers_parry(void);  // his shield turned a blow away with the right timing
void effects_triggers_bow(float drawn);  // every frame of Link's bow while he draws it, 0..1 (effects_bow.c); 0: shot
