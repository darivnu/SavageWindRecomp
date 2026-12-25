// The haptic effects of finding things (effects_items.h). What they feel like: ds_effects_table.h.
#include "effects_items.h"

#include "../hle.h"
#include "ds_effects.h"
#include "hit_side.h"

#define NEAR_M 6.0f  // a chest that opens farther away was not opened by his hand

void rt_chest_open(uint64_t chest) {
    float p[3], l[3];
    bool near = false;
    if (hit_actor_position(chest, p) && hit_link_position(l)) {
        float x = p[0] - l[0], y = p[1] - l[1], z = p[2] - l[2];
        near = x * x + y * y + z * z < NEAR_M * NEAR_M;
    }
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) LOG("[haptics] a chest opens%s\n", near ? "" : ", not next to Link: no effect");
    if (near) ds_effect_play(DS_EFFECT_CHEST_OPEN, 1, 0);
}

void effects_items_got(void) { ds_effect_play(DS_EFFECT_PICKUP, 1, 0); }
