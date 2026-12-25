// The haptic effects of the Champions' abilities (effects_champions.h). What they feel like: ds_effects_table.h.
// The hum of the spin that charges Urbosa's Fury is the spin's own, and Daruk's Protection goes with the parries.
#include "effects_champions.h"

#include "../hle.h"
#include "ds_effects.h"

void effects_champions_action(LinkAction a) {
    switch (a) {
    case LINK_ACTION_PlayerSuperJumpCharge: ds_effect_play(DS_EFFECT_GALE_CHARGE, 1, 0); break;
    case LINK_ACTION_PlayerSuperJump: ds_effect_play(DS_EFFECT_GALE_JUMP, 1, 0); break;
    default: break;
    }
}

void rt_urbosa_fury(void) {
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) LOG("[haptics] Urbosa's Fury\n");
    ds_effect_play(DS_EFFECT_FURY, 1, 0);
}

void rt_mipha_grace(void) {
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) LOG("[haptics] Mipha's Grace\n");
    ds_effect_play(DS_EFFECT_GRACE, 1, 0);
}
